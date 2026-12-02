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
 */
int mt_mtd_write_nm_wifi(char *name, loff_t to, size_t len, const u_char *buf)
{
	int ret = 0;
	size_t rdlen, wrlen;
	struct mtd_info *mtd;
	struct erase_info ei;
	u_char *bak = NULL;
	loff_t esize, blk_start, blk_end, pos;

	if (name == NULL || buf == NULL || len == 0)
		return -EINVAL;

	mtd = get_mtd_device_nm(name);
	if (IS_ERR(mtd))
		return -1;

	esize = (loff_t)mtd->erasesize;
	if (esize <= 0 || to < 0 || (loff_t)len > mtd->size - to) {
		put_mtd_device(mtd);
		return -EINVAL;
	}

	blk_start = (to / esize) * esize;
	blk_end = ((to + (loff_t)len + esize - 1) / esize) * esize;

	bak = kmalloc(esize, GFP_KERNEL);
	if (bak == NULL) {
		put_mtd_device(mtd);
		return -ENOMEM;
	}

	for (pos = blk_start; pos < blk_end; pos += esize) {
		loff_t cstart = (pos > to) ? pos : to;
		loff_t cend = (pos + esize < to + (loff_t)len) ? (pos + esize) : (to + (loff_t)len);
		size_t doff = (size_t)(cstart - pos);
		size_t soff = (size_t)(cstart - to);
		size_t clen = (size_t)(cend - cstart);

		if (clen == 0)
			continue;

		ret = mtd_read(mtd, pos, (size_t)esize, &rdlen, bak);
		if (ret != 0) {
			printk("mt_mtd_write_nm_wifi: read 0x%llx failed (%d)\n",
			       (unsigned long long)pos, ret);
			goto out;
		}

		if (rdlen != (size_t)esize)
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
			printk("mt_mtd_write_nm_wifi: erase 0x%llx failed (%d)\n",
			       (unsigned long long)pos, ret);
			goto out;
		}

		ret = mtd_write(mtd, pos, (size_t)esize, &wrlen, bak);
		if (ret != 0) {
			printk("mt_mtd_write_nm_wifi: write 0x%llx failed (%d)\n",
			       (unsigned long long)pos, ret);
			goto out;
		}

		if (wrlen != (size_t)esize)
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
