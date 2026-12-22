# 开发约束

## 版本号

- 库版本号保持当前值，不要擅自升级。
- 仅当用户明确要求升级版本时才修改版本号；`CMakeLists.txt` 的 `project(csm_arguments VERSION ...)` 与 `include/csm_arguments/base.h` 的 `CSM_ARGUMENTS_VERSION_*` 必须同步保持一致。
