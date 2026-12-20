# csm_massdata（vendored）

MassData 共享核心的 C 源码，来自 `NEVSTOP-LAB/CSM-MassData-Parameter-Support` 的 `Dev_2026Q4` 分支（commit `b575a81a27d64da73b86f910f3f9af9c6f79f8bf`）：

- `csm_massdata.c` / `csm_massdata.h`：`core/src/csm_massdata.c`、`core/include/csm_massdata.h`
- `LICENSE`：上游 MIT 许可

CSM-C-Arguments 的 MassData 接口直接链接这份核心，与 LabVIEW / C# / Python 共享同一份环形缓冲区与区域规则。
更新时用 `tools/update_massdata_core.py` 重新拉取并同步本目录。
