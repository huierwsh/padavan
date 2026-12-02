#include <linux/version.h>
#include <linux/module.h>
#include <linux/types.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/err.h>
#include <linux/slab.h>
#include <asm/io.h>
#include <linux/mtd/mtd.h>
#include <linux/mtd/map.h>
#include <linux/mtd/concat.h>
#include <linux/mtd/partitions.h>
#if defined (CONFIG_MIPS)
#include <asm/addrspace.h>
#endif

/*
 * 按擦除块写入 MTD 分区的 [to, to + len) 区间。
 *
 * 旧实现假设整个分区只有一个擦除块（NAND 单块场景），遇到 64KB 的 Config 分区
 * + 4KB erasesize 的 SPI NOR 时会因为 len > erasesize 直接返回 -E2BIG，
 * 导致 nvram_commit 永远失败。这里改成逐块 read-modify-erase-write。
 *
 * 注意：全程只用 32 位算术。32 位 MIPS 上 loff_t 除/乘会生成对 __divdi3 /
 * __muldi3 的调用，内核树里并没有这些符号，会直接导致 vmlinux 链接失败。
 * 这里涉及的偏移都在 4GB 以内（路由器 flash 最大 32MB），用 32 位足够。
 */
int mt_mtd_write_nm_wifi(char *name, loff_t to, size_t len, const u_char *buf)
{
	int ret = 0;
	size_t rdlen, wrlen;
	struct mtd_info *mtd;
	struct erase_info ei;
	u_char *bak = NULL;
	u32 esize, start, end, pos;
	u32 off, blen;

	if (name == NULL || buf == NULL || len == 0)
		return -EINVAL;

	mtd = get_mtd_device_nm(name);
	if (IS_ERR(mtd))
		return -1;

	esize = mtd->erasesize;
	off = (u32)to;
	blen = (u32)len;

	/* 偏移/长度必须留在 32 位范围内，否则本函数不支持 */
	if (esize == 0 || to < 0 || (u64)to + len > mtd->size ||
	    (u64)off + (u64)blen > 0xFFFFFFFFull) {
		put_mtd_device(mtd);
		return -EINVAL;
	}

	start = (off / esize) * esize;
	end = ((off + blen + esize - 1) / esize) * esize;

	bak = kmalloc(esize, GFP_KERNEL);
	if (bak == NULL) {
		put_mtd_device(mtd);
		return -ENOMEM;
	}

	for (pos = start; pos < end; pos += esize) {
		u32 cstart = (pos > off) ? pos : off;
		u32 cend = (pos + esize < off + blen) ? (pos + esize) : (off + blen);
		u32 doff = cstart - pos;
		u32 soff = cstart - off;
		u32 clen = cend - cstart;

		if (clen == 0)
			continue;

		ret = mtd_read(mtd, (loff_t)pos, esize, &rdlen, bak);
		if (ret != 0) {
			printk("mt_mtd_write_nm_wifi: read 0x%x failed (%d)\n", pos, ret);
			goto out;
		}

		if (rdlen != esize)
			printk("warning: ra_mtd_write: rdlen is not equal to erasesize\n");

		memcpy(bak + doff, buf + soff, clen);

#if (LINUX_VERSION_CODE < KERNEL_VERSION(4, 19, 0))
		ei.mtd = mtd;
		ei.callback = NULL;
		ei.priv = 0;
#endif
		ei.addr = (u_long)pos;
		ei.len = (u_long)esize;

		ret = mtd_erase(mtd, &ei);
		if (ret != 0) {
			printk("mt_mtd_write_nm_wifi: erase 0x%x failed (%d)\n", pos, ret);
			goto out;
		}

		ret = mtd_write(mtd, (loff_t)pos, esize, &wrlen, bak);
		if (ret != 0) {
			printk("mt_mtd_write_nm_wifi: write 0x%x failed (%d)\n", pos, ret);
			goto out;
		}

		if (wrlen != esize)
			printk("warning: ra_mtd_write: wrlen is not equal to erasesize\n");
	}

out:
	put_mtd_device(mtd);
	kfree(bak);

	return ret;
}
EXPORT_SYMBOL(mt_mtd_write_nm_wifi);


int mt_mtd_read_nm_wifi(char *name, loff_t from, size_t len, u_char *buf)
{
	int ret;
	size_t rdlen;
	struct mtd_info *mtd;

	mtd = get_mtd_device_nm(name);
	if (IS_ERR(mtd))
		return -1;

	ret = mtd_read(mtd, from, len, &rdlen, buf);

	if (rdlen != len)
			printk("warning: ra_mtd_read_nm: rdlen is not equal to len\n");

	put_mtd_device(mtd);

	return ret;
}
EXPORT_SYMBOL(mt_mtd_read_nm_wifi);
