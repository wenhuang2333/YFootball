# YFootball

YFootball 2027 核心代码仓库，仅收录**服务端代码、管理后台代码、核心算法与仿真代码、UE5 客户端控制与 UI 代码、数据生成算法脚本及独立单元测试**。

> 本仓库刻意不包含文档（除本 `README.md` 外）、3D 建模资产/脚本、Unreal `Content/` 资源、编译产物、运行时数据、音频、卡牌素材及临时文件。

## 目录结构

```text
.
├── server/                            # 后端服务与运营管理后台
│   ├── compose.yaml                   # Docker Compose（Postgres / Redis / API / Transcoder / Web）
│   ├── start.sh / start.ps1           # 本地一键启动脚本（仅限 127.0.0.1 开发调试）
│   ├── football-server/               # Go 服务端
│   │   ├── cmd/server/                # HTTP API、鉴权、玩家存档、联赛 v2、阵容与评分、单元测试
│   │   ├── cmd/transcoder/            # 媒体转码服务
│   │   ├── cmd/worker/                # 后台异步任务 Worker
│   │   ├── internal/coord/            # Redis 协调与租约
│   │   ├── internal/transcode/        # 转码任务与媒体处理
│   │   └── migrations/                # PostgreSQL 表结构迁移（001.sql, 002.sql）
│   └── admin-web/                     # Vue 3 + TypeScript + Element Plus 管理后台
│       ├── src/                       # 路由、状态管理、页面与通用组件
│       ├── nginx.conf / Dockerfile
│       └── smoke.mjs                  # 后台页面冒烟测试脚本
├── YFootball2027Unreal/               # UE 5.9 客户端与仿真核心代码（保留原相对路径与 #include）
│   ├── YFootball2027Unreal.uproject
│   ├── Source/
│   │   ├── *.Target.cs
│   │   └── YFootball2027Unreal/
│   │       ├── SimCore/               # 纯 C++20 比赛仿真内核（AI 决策、球物理、阵型、定位球、球网、训练）
│   │       ├── Data/                  # 数据类型、HTTP 同步客户端、战术、士气、天气、阵容磨合度、联赛 v2
│   │       ├── Match3D/               # 比赛管理器、GameMode、PlayerController、Actor 与动作桥接
│   │       ├── Facility3D/            # 青训设施逻辑 Actor
│   │       └── UI/                    # Slate 界面与各业务视图
│   └── Tools/                         # 仅保留仿真/算法验证代码（已剔除建模、渲染、截图脚本）
│       ├── MatchAI/                   # AI 基准、回放、场景、转换与校验工具（含离线回放查看器模板）
│       ├── Match46/                   # verify.cpp / check.sh
│       ├── MatchGoal/                 # profile.cpp
│       ├── Player32/                  # season33.cpp / skills32.cpp
│       └── PlayerPerformance/         # 11 个纯 C++ 动作与物理判定单元测试
├── tests/
│   └── simcore/                       # 11 个独立 C++20 SimCore / 天气回归测试
└── data/                              # 仅保留属性与赛程/杯赛生成算法 Python 脚本（不含数据文件）
    ├── attr_v2_pipeline.py            # 属性体系 v2.1 映射与缩放管线（232 深层 / 30 服务端 / 32 UE5）
    └── club/                          # 联赛、杯赛赛制引擎、种子与赛季日程编排算法
```

## 常用构建与验证命令

### 1. 服务端（Go）

```bash
cd server/football-server
go test ./...
go build -o data-server ./cmd/server
go build -o transcoder ./cmd/transcoder
go build -o worker ./cmd/worker
```

生产环境通过 `server/compose.yaml` 部署，需提供 `DB_PASSWORD`、`ADMIN_PASSWORD`（不少于 12 字节）等环境变量；`start.sh` 仅用于本地 `127.0.0.1` 调试（本地测试模式默认关闭数据库并启用开发测试账号，通过 `LOCAL_CARD_DIR` 指定卡牌目录）。

### 2. 管理后台（Vue 3 + TypeScript）

```bash
cd server/admin-web
npm ci
npm run test     # vue-tsc --noEmit
npm run build
```

### 3. 核心仿真独立 C++20 测试（无需启动 UE）

在仓库根目录执行：

```bash
# Match46 核心校验
bash YFootball2027Unreal/Tools/Match46/check.sh

# 编译运行任意独立单元测试（tests/simcore/）
clang++ -std=c++20 -O2 -IYFootball2027Unreal/Source/YFootball2027Unreal tests/simcore/shootout27.cpp -o /tmp/shootout27 && /tmp/shootout27
clang++ -std=c++20 -O2 -IYFootball2027Unreal/Source/YFootball2027Unreal tests/simcore/weather29.cpp -o /tmp/weather29 && /tmp/weather29
clang++ -std=c++20 -O2 -IYFootball2027Unreal/Source/YFootball2027Unreal tests/simcore/training42.cpp -o /tmp/training42 && /tmp/training42
clang++ -std=c++20 -O2 -IYFootball2027Unreal/Source/YFootball2027Unreal tests/simcore/goal_net.cpp -o /tmp/goal_net && /tmp/goal_net
```

### 4. UE 客户端模块

将 `YFootball2027Unreal/Source/` 与 `YFootball2027Unreal.uproject` 放入对应的 UE 5.9 工程（需配合工程侧 `Content/` 与 `Config/`）即可由 UnrealBuildTool 编译。

## 说明

- `data/` 与 `YFootball2027Unreal/Tools/MatchAI/verify.sh` 中的部分离线脚本在完整工程中读取外部数据表、归档快照或资源目录，本仓库按要求仅保留代码本身。
- `server/football-server/cmd/server/local_cards.go` 与 `data/attr_v2_pipeline.py` 已移除本机绝对路径硬编码，改为相对路径 / 环境变量（`LOCAL_CARD_DIR`、`YF_PROJECT_ROOT`）。
- `.gitignore` 已屏蔽文档、建模、二进制、运行时数据与密钥文件，后续提交请保持目录边界清晰。
