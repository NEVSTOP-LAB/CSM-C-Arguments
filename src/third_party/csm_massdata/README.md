# csm_massdata

MassData 共享核心的 C 源码，编进 `csm_arguments` 动态库。

- 上游：[NEVSTOP-LAB/CSM-MassData-Parameter-Support](https://github.com/NEVSTOP-LAB/CSM-MassData-Parameter-Support)，`Dev_2026Q4` 分支，commit `fafd7f03ec8080a04525e6ec41f16a738a3e8d64`
- `include/`：上游 `core/include/`
- `src/`：上游 `core/src/`
- `LICENSE`：上游 MIT 许可

构建时 CMake 生成 `CSM_MASSDATA_API` 为空的私有头文件，`CSM_*` MassData 符号不从 `csm_arguments` 导出。
本目录由 `tools/update_massdata_source.py` 同步，不手工修改。
