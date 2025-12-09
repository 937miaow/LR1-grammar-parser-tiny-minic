# LR(1) 语法分析器（Tiny & Mini-C）

本项目基于 Qt6 Widgets 实现 LR(1) 文法分析、First/Follow 计算、LR(0)/LR(1) 自动机构建、LR(1) 表驱动语法分析，以及语法树与四元组生成，支持 Tiny 语言完整测试，并扩展支持 Mini-C 子集（语法分析+通用语法树+四元组）。

## 项目结构

- `CMakeLists.txt`：构建配置，启用 Qt6 AUTOUIC/AUTOMOC。
- `src/`
  - `mainwindow.cpp/ui`：GUI 逻辑与界面布局。
  - `core/grammar.cpp`：BNF 文法解析，支持 `#` 为空产生式。
  - `core/first_follow.cpp`：First/Follow 计算。
  - `core/lr0.cpp`：LR(0) DFA 构建与 SLR 判定。
  - `core/lr1.cpp`：LR(1) 自动机与分析表生成。
  - `core/myparser.cpp`：LR(1) 表驱动语法分析，记录步骤并生成通用规约语法树。
  - `core/quadruple.cpp`：四元组生成（Tiny 全量，Mini-C 子集）。
  - `core/syntax_tree.cpp`：Tiny 专用语义语法树生成器。
- `include/`：头文件。
- `test/`：示例文法与词法输出（Tiny、Mini-C）。
- `docs/`：任务说明与示例语法树格式。

## 构建与运行

1. 安装依赖：Qt 6（Widgets 模块）、CMake >= 3.21、C++20 编译器。
2. 生成构建目录并配置：

```bash
cmake -B build -S . -DCMAKE_PREFIX_PATH="<Qt6安装路径>"
```

3. 编译：

```bash
cmake --build build
```

4. 运行可执行文件（位于 `build/` 对应生成目录）。

## GUI 使用流程

1. **加载文法**：在“文法”页签点击“打开文法文件”，选择 BNF 文法（例如 `docs/任务二.md` 中的 Tiny 文法或 `test/mini-c/mini-c.txt`）。文本框可编辑，修改后点击“计算 First/Follow”或“生成 LR(1) DFA 和表”会重新解析。
2. **计算 First/Follow**：点击“计算 First/Follow”，结果显示在 “First / Follow” 页签两张表中。
3. **生成 LR(0)/SLR**：点击“生成 LR(0) DFA”，在 “LR(0) / SLR” 页签查看项目集、转换及 SLR(1) 判定。
4. **生成 LR(1) 自动机与表**：点击“生成 LR(1) DFA 和表”，在对应页签查看状态集、转换、分析表。
5. **加载词法输出（lex）**：点击“打开词法输出”选择 Task1 产生的 lex 文件（如 `test/tiny/sample3.lex` 或 `test/mini-c/sample_control.lex`）。
6. **运行语法分析**：点击“开始语法分析”。在 “分析过程与语法树” 页签可查看：
   - LR(1) 分析步骤表（状态栈、符号栈、输入、动作）。
   - 目录式语法树（QTreeView）。
   - 多叉树视图（QGraphicsView，可滚动）。
7. **查看四元组**：在 “中间代码（四元组）” 页签查看生成结果。

## 语法树与四元组说明

- **Tiny**：
  - 语法树使用手写语义构建（`SyntaxTreeBuilder`），目录式与多叉树公用同一棵树，节点命名参考文档示例（如 `assign(fact)`、`until(=)`）。
  - 四元组完整覆盖 read/write/assign/if-else/repeat/表达式，跳转使用小写 `j<`/`j==`/`j`，末尾附加空四元组作为出口。
- **Mini-C 子集**：
  - 语法树来自 LR 规约通用树（`myparser`），可展示规约层级。
  - 四元组支持 if/else、while、return、赋值与自增自减、表达式；声明行被跳过（不产出代码）。

## 使用注意

- 文法中的 `#` 表示空产生式，内部存储为空 RHS；终结符需与 lex token 映射一致（Tiny: `identifier/number/:=`；Mini-C: `ID/NUM/=` 等）。
- Tiny 专用的分号过滤仅对含 `:=` 的文法启用，Mini-C 不做分号清洗。
- 非 Tiny 文法若四元组生成暂未覆盖的结构，会在结果中提示“跳过”；不会阻塞语法分析。
- 若遇到 “No ACTION ...” 报错，优先检查终结符映射与文法是否匹配 lex 文件。

## 示例资源

- Tiny 词法输出：`test/tiny/sample.lex`、`sample2.lex`、`sample3.lex`。
- Mini-C 文法：`test/mini-c/mini-c.txt`。
- Mini-C 词法输出：`test/mini-c/sample-basic.lex`、`sample_control.lex`。
