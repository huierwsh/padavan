# K2P AP 构建

本仓库 fork 自 world28afk/padavan（上游 TurBoTse/padavan，4.4 内核），仅用于通过 GitHub Actions 编译 PHICOMM K2P 的纯净固件，做纯 AP 使用。

- 构建目标：K2P（原版模板，未改动功能集）
- 触发方式：push 到任意分支自动编译，artifact 与 release 里取 `*.trx`
- 刷机：Breed 刷入，或 Padavan WebUI 内「固件升级」上传
- 建议：刷完后做一次恢复出厂；AP 模式关闭 DHCP，LAN 口接上级路由
