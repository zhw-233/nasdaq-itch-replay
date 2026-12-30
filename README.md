# Nasdaq TotalView-ITCH 5.0 逐笔行情回放器

基于 C++20 实现的离线二进制行情回放与单标的可见订单簿（Order Book）重建工具。程序流式读取 `BinaryFILE` 分帧的 **Nasdaq TotalView-ITCH 5.0** 消息流（支持本地文件或标准输入管道），通过证券目录消息解析目标股票 `Stock Locate`，逐笔维护在簿限价订单，并在最优买卖报价（BBO，Best Bid and Offer）的价格或总股数发生变化时输出 CSV 快照与会话完整性摘要。

---

## 核心特性与设计

- **流式二进制解析与精确定位诊断**：
  - `FrameReader` 按 2 字节大端长度前缀流式分帧，复用单帧缓冲区并以 `std::string_view` 零拷贝传递消息体；
  - 识别全部 **23 类 ITCH 5.0 消息**并校验精确体长，维护当前帧与下一帧双位置状态，遇到截断、非法类型、长度不符或订单簿异常时精确报告 `record_no` 与 `byte_offset`。
- **双索引订单簿与明确不变量**：
  - `std::unordered_map<uint64_t, Order>` 按 64 位订单引用号维护活跃订单（方向、价格、剩余股数）；
  - 双 `std::map<uint32_t, uint64_t>` 分别按价格升序聚合买盘与卖盘档位总股数；
  - **不变量**：活跃订单余量严格大于 0；任一档位总量恒等于该档全部活跃订单余量之和；订单或档位归零时立即擦除，杜绝幽灵空档。
- **关键协议与数值细节**：
  - 价格采用 4 位定点整数（$10^{-4}$ 美元）存储与比较，规避浮点精度误差；档位总量使用 64 位无符号整数并在累加前执行防溢出检查与异常回滚；
  - `U`（替换单）采用“先拷贝原单值、插入新单、再重查原单扣减全部余量”策略，规避 `unordered_map` 扩容（rehash）导致的迭代器失效，同时保证新单插入失败时原单状态无损；
  - `C`（带价成交）严格从原挂单所在价位扣减可见余量；仅当更新完成后的 BBO 快照（含价格与数量）与上一快照不同时才写出 CSV，确保单笔替换至多触发一次报价输出。

### 复杂度分析

设当前活跃订单数为 $N$（峰值为 $N_{\max}$），买卖双边非空价位总数为 $P$（$P \le N$，峰值为 $P_{\max}$），最大帧长为 $L$：

| 操作 | 时间复杂度（期望） | 说明 |
| --- | --- | --- |
| 新增订单（`A` / `F`） | $O(1 + \log(P + 1))$ | 哈希表插入 + 红黑树档位查找/累加 |
| 成交 / 撤单 / 删除（`E` / `C` / `X` / `D`） | $O(1 + \log(P + 1))$ | 哈希表按 ID 定位 + 档位扣减与归零擦除 |
| 替换订单（`U`） | $O(1 + \log(P + 1))$ | 一次新增 + 一次原单重查与全量扣减 |
| 最优报价查询（`bbo()`） | $O(1)$ | 买盘取 `rbegin()`，卖盘取 `begin()` |
| 峰值内存占用 | $O(N_{\max} + P_{\max} + L)$ | 流式输出 CSV，不驻留历史事件（哈希桶按活跃峰值保留容量） |

---

## 支持的 ITCH 5.0 消息范围

| 消息类型 | 体长（字节） | 处理方式 |
| --- | --- | --- |
| `S`（System Event） | 12 | 跟踪系统事件码 `O`（消息开始）与 `C`（消息结束），校验结束标记后无多余消息 |
| `R`（Stock Directory） | 39 | 解析 8 字节证券代码（去除右侧空格）并绑定当日 2 字节 `Stock Locate`，检测映射冲突 |
| `A` / `F`（Add Order / with MPID） | 36 / 40 | 校验买卖方向（`B` / `S`），新增可见限价订单并累加对应档位 |
| `E` / `C`（Order Executed / with Price） | 31 / 36 | 按原单挂单方向与挂单价格扣减成交股数 |
| `X`（Order Cancel） | 23 | 部分撤单，扣减指定股数 |
| `D`（Order Delete） | 19 | 删除该活跃订单全部剩余股数 |
| `U`（Order Replace） | 35 | 继承原单方向，以新 ID、新价格与新总股数替换原单 |
| 其余 14 类标准消息（`H Y L V W K J h P Q B I N O`） | 固定长度 | 执行类型与精确帧长校验后安全跳过 |

---

## 构建与快速开始

### 环境要求

- **CMake** >= 3.20
- **C++20** 编译器（Linux / macOS：GCC / Clang / AppleClang）
- **Python** >= 3.9（仅启用 `BUILD_TESTING` 运行集成测试或生成合成样本时需要，无第三方依赖）

### 编译与运行测试

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

仅编译核心库与命令行工具（跳过测试与 Python 依赖）：

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build --parallel
```

### 运行示例

使用内置生成器构造一份 402 字节的合成 ITCH 会话样本，并回放目标股票 `TEST`：

```bash
python3 tests/fixture.py build/example.itch
./build/itch-replay --input build/example.itch --symbol TEST
```

**标准输出（`stdout`，仅当 BBO 变化时写出）：**

```csv
record_no,timestamp_ns,bid_price,bid_size,ask_price,ask_size
3,36000000000003,100.0000,100,,
4,36000000000004,100.0000,150,,
6,36000000000006,100.0000,150,100.1000,70
7,36000000000007,100.0000,110,100.1000,70
8,36000000000008,100.0000,90,100.1000,70
9,36000000000009,100.0000,30,100.1000,70
10,36000000000010,99.9500,25,100.1000,70
11,36000000000011,99.9000,80,100.1000,70
12,36000000000012,99.9000,80,,
```

**诊断输出（`stderr`）：**

```text
records=13 order_events=10 bbo_changes=9 itch_start=yes itch_end=yes binary_end=yes status=complete
```

同时支持**标准输入流（`--input -`）**与**仅摘要模式（`--summary-only`，跳过 CSV 格式化但完整执行解码与建簿校验）**：

```bash
cat build/example.itch | ./build/itch-replay --input - --symbol TEST --summary-only
```

---

## 目录结构与测试体系

```text
.
├── CMakeLists.txt          # 构建脚本与三项 CTest 注册
├── include/itch/
│   ├── book.hpp            # 订单簿状态机、事件与 BBO 类型定义
│   └── replay.hpp          # 流式回放接口与配置项
├── src/
│   ├── book.cpp            # 订单与价位双索引维护及不变量校验
│   ├── replay.cpp          # BinaryFILE 分帧、ITCH 5.0 解码与 CSV/摘要输出
│   └── main.cpp            # CLI 参数解析、文件/stdin 输入分发与退出码控制
├── scripts/
│   └── bench.py            # 大样本合成行情生成与吞吐基线测量脚本
└── tests/
    ├── smoke.cpp           # CTest [first-quotes]：基础建簿与双边报价演进冒烟验证
    ├── book_test.cpp       # CTest [order-book]：10 步手算生命周期 + 异常无损回滚与 64 位聚合断言
    ├── fixture.py          # 合成 ITCH 5.0 二进制帧编码器
    ├── expected.csv        # 手算样本对应的逐字节期望 CSV
    └── test_replay.py      # CTest [replay-cli]：CLI/管道测试、22 组协议异常边界与 10,000 条确定性差分测试
```

其中 `tests/test_replay.py` 内置了一个**仅按单号字典全量扫描求最优价的朴素参考实现**，在固定随机种子下生成 10,000 条涵盖 `A / F / E / C / X / D / U` 的二进制事件流，与 C++ 增量订单簿输出逐字节比对 CSV 与统计摘要，用于交叉验证增量状态更新的一致性。

---

## 设计边界与已知限制

- **单场所、单标的可见限价簿**：重建单一 ITCH 数据源中指定股票的可见挂单 BBO，不涉及多交易所合并报价（NBBO）、隐藏单、主动撮合或同价位 FIFO 排队位置模拟；`P` / `Q` 等非入簿成交报文在校验帧长后跳过。
- **离线顺序流式处理**：面向离线文件或管道字节流，不包含实时组播网络接收（如 MoldUDP64）与丢包重传恢复。
- **基于会话标记的完整性判定**：`status=complete` 表示完整观测到 `S/O`（系统消息开始）、`S/C`（系统消息结束）以及 `BinaryFILE` 尾部 `0x0000` 结束帧；在已解析到目标股票目录的前提下，帧边界处的提前 EOF 会以退出码 `0` 输出 `status=incomplete`，而帧内截断、未找到目标股票或协议违规则返回退出码 `1`。标记完整性不替代上游序列号缺口检测。
- **符号绑定与活跃单号约束**：通过 `R` 目录消息建立 `Stock Locate` 过滤后续订单事件，目录到达前的订单消息将被跳过；订单引用号唯一性约束作用于当前在簿的活跃订单。

---

## 性能基线（v1 STL 实现）

- **环境**：Apple M5 / Apple clang 21.0.0 / `-DCMAKE_BUILD_TYPE=Release`（`-O3 -DNDEBUG`）
- **样本**：`scripts/bench.py` 以固定种子 `20261230` 生成的单标的合成订单流（`30.33 MiB`，共 `1,000,003` 条记录，含 `1,000,000` 条覆盖全部 7 类订单的事件；热身后活跃订单控制在 500～5,000 笔且稳态分布偏向上限，买卖各 20 个价位档位，共触发 `52,373` 次 BBO 变化）
- **口径**：端到端进程墙钟时间（含进程启动与文件读取）；样本预热 1 次进入 Page Cache 后连续运行 5 次取中位数：

| 模式 | 中位耗时 | 吞吐量 | 摊销耗时 |
| --- | --- | --- | --- |
| `--summary-only`（解码 + 订单簿更新） | `0.0683 s` | `14.65 M records/s` | `68.3 ns/record` |
| 完整 CSV 输出（`stdout` 重定向至 `DEVNULL`） | `0.0944 s` | `10.60 M records/s` | `94.4 ns/record` |

复现命令：

```bash
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel
python3 scripts/bench.py --regenerate
```

---

## License

[MIT License](LICENSE)
