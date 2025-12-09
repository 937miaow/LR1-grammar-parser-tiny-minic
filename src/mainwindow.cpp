#include "mainwindow.h"

#include <QDebug>
#include <QFile>
#include <QFileDialog>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsView>
#include <QPen>
#include <QBrush>
#include <QMessageBox>
#include <QRegularExpression>
#include <QStandardItem>
#include <QStringList>
#include <QTextStream>

#include <functional>
#include <unordered_map>
#include <limits>

#include "ui_mainwindow.h"

using task2::Grammar;
using task2::FirstFollowCalculator;
using task2::LR0Automaton;
using task2::LR0Builder;
using task2::LR1Builder;
using task2::LR1Parser;
using task2::LR1Table;
using task2::ParseResult;
using task2::Production;
using task2::QuadrupleGenerator;
using task2::SyntaxTreeBuilder;
using task2::Token;
using task2::kEndMarker;

namespace {

QString JoinSet(const std::set<std::string>& s) {
    QStringList list;
    for (const auto& v : s) list << QString::fromStdString(v);
    return list.join(", ");
}

QString ItemToString(const Production& p, int dot) {
    QStringList parts;
    parts << QString::fromStdString(p.lhs) + " ->";
    for (int i = 0; i <= static_cast<int>(p.rhs.size()); ++i) {
        if (i == dot) parts << "·";
        if (i < static_cast<int>(p.rhs.size())) parts << QString::fromStdString(p.rhs[i]);
    }
    return parts.join(" ");
}

}  // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow) {
    ui->setupUi(this);
    InitConnections();
}

MainWindow::~MainWindow() { delete ui; }

void MainWindow::InitConnections() {
    connect(ui->btnOpenGrammar, &QPushButton::clicked, this, &MainWindow::OnOpenGrammarFile);
    connect(ui->btnOpenLex, &QPushButton::clicked, this, &MainWindow::OnOpenLexFile);
    connect(ui->btnComputeFF, &QPushButton::clicked, this, &MainWindow::OnComputeFirstFollow);
    connect(ui->btnBuildLR0, &QPushButton::clicked, this, &MainWindow::OnBuildLR0);
    connect(ui->btnBuildLR1, &QPushButton::clicked, this, &MainWindow::OnBuildLR1);
    connect(ui->btnRunParsing, &QPushButton::clicked, this, &MainWindow::OnRunParsing);
}

void MainWindow::OnOpenGrammarFile() {
    const QString file = QFileDialog::getOpenFileName(this, tr("选择BNF文法文件"), QString(), tr("文本文件 (*.txt *.lex *.bnf);;所有文件 (*.*)"));
    if (file.isEmpty()) return;
    ui->lineGrammarPath->setText(file);
    QFile f(file);
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        ui->textGrammar->setPlainText(QString::fromUtf8(f.readAll()));
        LoadGrammarFromEditor();
    } else {
        QMessageBox::warning(this, tr("读取失败"), tr("无法打开文法文件: %1").arg(file));
    }
}

void MainWindow::OnOpenLexFile() {
    const QString file = QFileDialog::getOpenFileName(this, tr("选择词法输出文件"), QString(), tr("lex 输出 (*.lex *.txt);;所有文件 (*.*)"));
    if (file.isEmpty()) return;
    ui->lineLexPath->setText(file);
    if (!LoadLexFile(file)) {
        QMessageBox::warning(this, tr("读取失败"), tr("无法解析词法文件: %1").arg(file));
    } else {
        QMessageBox::information(this, tr("提示"), tr("词法文件已加载，找到 %1 个 token").arg(tokens_.size()));
    }
}

bool MainWindow::LoadGrammarFromEditor() {
    const QString text = ui->textGrammar->toPlainText();
    const auto lines_q = text.split('\n', Qt::KeepEmptyParts);
    std::vector<std::string> lines;
    lines.reserve(lines_q.size());
    for (const auto& l : lines_q) lines.push_back(l.toStdString());
    try {
        grammar_ = Grammar::FromLines(lines);
        ui->labelStartSymbol->setText(tr("开始符号: %1").arg(QString::fromStdString(grammar_->start_symbol())));
        ff_.reset();
        lr0_.reset();
        slr_result_.reset();
        lr1_builder_.reset();
        lr1_table_.reset();
        lr1_prods_.clear();
        return true;
    } catch (const std::exception& ex) {
        QMessageBox::critical(this, tr("文法错误"), QString::fromUtf8(ex.what()));
        return false;
    }
}

void MainWindow::OnComputeFirstFollow() {
    if (!LoadGrammarFromEditor()) return;
    ff_.emplace(*grammar_);
    ff_->ComputeFirst();
    ff_->ComputeFollow();
    UpdateFirstFollowViews();
}

void MainWindow::OnBuildLR0() {
    if (!ff_) {
        OnComputeFirstFollow();
        if (!ff_) return;
    }
    LR0Builder builder(*grammar_, *ff_);
    lr0_ = builder.Build();
    slr_result_ = builder.CheckSLR1();
    UpdateLR0Views();
}

void MainWindow::OnBuildLR1() {
    if (!LoadGrammarFromEditor()) return;
    lr1_builder_.emplace(*grammar_);
    lr1_builder_->Build();
    lr1_table_ = lr1_builder_->table();
    lr1_prods_ = lr1_builder_->augmented_productions();
    UpdateLR1Views();
}

void MainWindow::OnRunParsing() {
    if (!lr1_table_) {
        OnBuildLR1();
        if (!lr1_table_) return;
    }
    if (tokens_.empty()) {
        if (ui->lineLexPath->text().isEmpty()) {
            QMessageBox::warning(this, tr("缺少输入"), tr("请先加载词法输出文件"));
            return;
        }
        if (!LoadLexFile(ui->lineLexPath->text())) {
            QMessageBox::warning(this, tr("读取失败"), tr("无法解析词法文件"));
            return;
        }
    }

    LR1Parser parser(*grammar_, *lr1_table_, lr1_prods_);
    ParseResult result = parser.Parse(tokens_);

    const bool is_tiny = grammar_ && grammar_->terminals().count(":=");

    // Tiny: 使用手写语义树；其他文法：使用 LR 规约生成的通用语法树。
    if (is_tiny) {
        try {
            SyntaxTreeBuilder builder;
            result.tree = builder.Build(tokens_);
        } catch (const std::exception& ex) {
            result.errors.push_back("语法树构建失败: " + std::string(ex.what()));
        }
    }

    QuadrupleGenerator gen;
    std::vector<task2::Quadruple> quads;
    try {
        quads = gen.Generate(tokens_, is_tiny ? task2::QuadLanguage::kTiny : task2::QuadLanguage::kMiniC);
    } catch (const std::exception& ex) {
        // Quadruple generation is Tiny-specific; ignore for other grammars.
        result.errors.push_back("四元组生成跳过: " + std::string(ex.what()));
    }

    UpdateParsingViews(result, quads);

    if (!result.success) {
        QStringList errs;
        for (const auto& e : result.errors) errs << QString::fromStdString(e);
        QMessageBox::warning(this, tr("分析失败"), errs.join("\n"));
    } else {
        QMessageBox::information(this, tr("分析完成"), tr("语法分析成功"));
    }
}

void MainWindow::UpdateFirstFollowViews() {
    if (!ff_) return;
    model_first_ = std::make_unique<QStandardItemModel>();
    model_follow_ = std::make_unique<QStandardItemModel>();
    model_first_->setHorizontalHeaderLabels({tr("非终结符"), tr("First 集合")});
    model_follow_->setHorizontalHeaderLabels({tr("非终结符"), tr("Follow 集合")});

    int row = 0;
    for (const auto& kv : ff_->first()) {
        QList<QStandardItem*> items;
        items << new QStandardItem(QString::fromStdString(kv.first))
              << new QStandardItem(JoinSet(kv.second));
        model_first_->appendRow(items);
        ++row;
    }

    for (const auto& kv : ff_->follow()) {
        QList<QStandardItem*> items;
        items << new QStandardItem(QString::fromStdString(kv.first))
              << new QStandardItem(JoinSet(kv.second));
        model_follow_->appendRow(items);
    }

    ui->tableFirst->setModel(model_first_.get());
    ui->tableFollow->setModel(model_follow_.get());
}

void MainWindow::UpdateLR0Views() {
    if (!lr0_) return;
    model_lr0_states_ = std::make_unique<QStandardItemModel>();
    model_lr0_edges_ = std::make_unique<QStandardItemModel>();
    model_lr0_states_->setHorizontalHeaderLabels({tr("状态"), tr("项目集")});
    model_lr0_edges_->setHorizontalHeaderLabels({tr("From"), tr("符号"), tr("To")});

    // states
    std::vector<Production> prods = grammar_->productions();
    prods.insert(prods.begin(), Production{grammar_->start_symbol() + "'", {grammar_->start_symbol()}});
    for (const auto& st : lr0_->states) {
        QStringList item_strs;
        for (const auto& it : st.items) {
            const auto& prod = prods[it.production_index];
            item_strs << ItemToString(prod, it.dot);
        }
        QList<QStandardItem*> row;
        row << new QStandardItem(QString::number(st.id))
            << new QStandardItem(item_strs.join("\n"));
        model_lr0_states_->appendRow(row);
    }

    for (const auto& kv : lr0_->transitions) {
        int from = kv.first;
        for (const auto& edge : kv.second) {
            QList<QStandardItem*> row;
            row << new QStandardItem(QString::number(from))
                << new QStandardItem(QString::fromStdString(edge.first))
                << new QStandardItem(QString::number(edge.second));
            model_lr0_edges_->appendRow(row);
        }
    }

    ui->tableLR0States->setModel(model_lr0_states_.get());
    ui->tableLR0Edges->setModel(model_lr0_edges_.get());

    if (slr_result_) {
        QString text = slr_result_->is_slr1 ? tr("SLR(1) 判定: 是") : tr("SLR(1) 判定: 否");
        if (!slr_result_->conflicts.empty()) {
            QStringList c;
            for (const auto& s : slr_result_->conflicts) c << QString::fromStdString(s);
            text += " (" + c.join("; ") + ")";
        }
        ui->labelSLRResult->setText(text);
    }
}

void MainWindow::UpdateLR1Views() {
    if (!lr1_builder_) return;
    model_lr1_states_ = std::make_unique<QStandardItemModel>();
    model_lr1_edges_ = std::make_unique<QStandardItemModel>();
    model_lr1_table_ = std::make_unique<QStandardItemModel>();

    model_lr1_states_->setHorizontalHeaderLabels({tr("状态"), tr("项目集")});
    model_lr1_edges_->setHorizontalHeaderLabels({tr("From"), tr("符号"), tr("To")});

    // states
    const auto& states = lr1_builder_->states();
    for (const auto& st : states) {
        QStringList item_strs;
        for (const auto& it : st.items) {
            const auto& prod = lr1_prods_[it.production_index];
            item_strs << ItemToString(prod, it.dot) + ", " + QString::fromStdString(it.lookahead);
        }
        QList<QStandardItem*> row;
        row << new QStandardItem(QString::number(st.id))
            << new QStandardItem(item_strs.join("\n"));
        model_lr1_states_->appendRow(row);
    }

    for (const auto& kv : lr1_builder_->transitions()) {
        int from = kv.first;
        for (const auto& edge : kv.second) {
            QList<QStandardItem*> row;
            row << new QStandardItem(QString::number(from))
                << new QStandardItem(QString::fromStdString(edge.first))
                << new QStandardItem(QString::number(edge.second));
            model_lr1_edges_->appendRow(row);
        }
    }

    // LR(1) table
    std::vector<std::string> terminals(grammar_->terminals().begin(), grammar_->terminals().end());
    std::vector<std::string> nonterminals(grammar_->nonterminals().begin(), grammar_->nonterminals().end());
    model_lr1_table_->setColumnCount(1 + terminals.size() + nonterminals.size());
    QStringList headers;
    headers << tr("状态");
    for (const auto& t : terminals) headers << QString::fromStdString(t);
    for (const auto& nt : nonterminals) headers << QString::fromStdString(nt);
    model_lr1_table_->setHorizontalHeaderLabels(headers);

    for (const auto& st : states) {
        QList<QStandardItem*> row;
        row << new QStandardItem(QString::number(st.id));
        // ACTION
        for (const auto& t : terminals) {
            QString cell;
            auto act_row = lr1_table_->action.find(st.id);
            if (act_row != lr1_table_->action.end()) {
                auto act = act_row->second.find(t);
                if (act != act_row->second.end()) {
                    if (act->second.type == task2::LR1Action::kShift) {
                        cell = "S" + QString::number(act->second.target);
                    } else if (act->second.type == task2::LR1Action::kReduce) {
                        cell = "R" + QString::number(act->second.target);
                    } else if (act->second.type == task2::LR1Action::kAccept) {
                        cell = "ACC";
                    }
                }
            }
            row << new QStandardItem(cell);
        }
        // GOTO
        for (const auto& nt : nonterminals) {
            QString cell;
            auto gt_row = lr1_table_->goto_table.find(st.id);
            if (gt_row != lr1_table_->goto_table.end()) {
                auto gt = gt_row->second.find(nt);
                if (gt != gt_row->second.end()) cell = QString::number(gt->second);
            }
            row << new QStandardItem(cell);
        }
        model_lr1_table_->appendRow(row);
    }

    ui->tableLR1States->setModel(model_lr1_states_.get());
    ui->tableLR1Edges->setModel(model_lr1_edges_.get());
    ui->tableLR1->setModel(model_lr1_table_.get());
}

void MainWindow::UpdateParsingViews(const ParseResult& result, const std::vector<task2::Quadruple>& quads) {
    model_parsing_ = std::make_unique<QStandardItemModel>();
    model_parsing_->setHorizontalHeaderLabels({tr("步"), tr("状态栈"), tr("符号栈"), tr("输入"), tr("动作")});
    for (const auto& st : result.steps) {
        auto join_int = [](const std::vector<int>& v) {
            QStringList l; for (int x : v) l << QString::number(x); return l.join(" "); };
        auto join_str = [](const std::vector<std::string>& v) {
            QStringList l; for (const auto& x : v) l << QString::fromStdString(x); return l.join(" "); };
        QList<QStandardItem*> row;
        row << new QStandardItem(QString::number(st.step))
            << new QStandardItem(join_int(st.state_stack))
            << new QStandardItem(join_str(st.symbol_stack))
            << new QStandardItem(QString::fromStdString(st.input))
            << new QStandardItem(QString::fromStdString(st.action_desc));
        model_parsing_->appendRow(row);
    }
    ui->tableParsing->setModel(model_parsing_.get());

    // Tree views
    auto build_tree_model = [](const task2::SyntaxTree& root) {
        auto model = std::make_unique<QStandardItemModel>();
        model->setHorizontalHeaderLabels({QObject::tr("节点")});
        if (!root) return model;
        std::function<void(const task2::SyntaxTree&, QStandardItem*)> dfs = [&](const task2::SyntaxTree& node, QStandardItem* parent) {
            auto item = new QStandardItem(QString::fromStdString(node->label));
            if (parent) {
                parent->appendRow(item);
            } else {
                model->appendRow(item);
            }
            for (const auto& c : node->children) dfs(c, item);
        };
        dfs(root, nullptr);
        return model;
    };

    auto model_dir = build_tree_model(result.tree);
    ui->treeDirectory->setModel(model_dir.release());

    // Multi-way tree drawn on QGraphicsView
    scene_tree_graph_ = BuildTreeScene(result.tree);
    ui->treeGraph->setScene(scene_tree_graph_.get());

    // Quadruples
    model_quad_ = std::make_unique<QStandardItemModel>();
    model_quad_->setHorizontalHeaderLabels({tr("op"), tr("arg1"), tr("arg2"), tr("result")});
    for (const auto& q : quads) {
        QList<QStandardItem*> row;
        row << new QStandardItem(QString::fromStdString(q.op))
            << new QStandardItem(QString::fromStdString(q.arg1))
            << new QStandardItem(QString::fromStdString(q.arg2))
            << new QStandardItem(QString::fromStdString(q.result));
        model_quad_->appendRow(row);
    }
    ui->tableQuad->setModel(model_quad_.get());
}

std::unique_ptr<QGraphicsScene> MainWindow::BuildTreeScene(const task2::SyntaxTree& root) {
    auto scene = std::make_unique<QGraphicsScene>();
    if (!root) return scene;

    struct LayoutInfo {
        double x;
        double y;
    };

    const double node_w = 70.0;
    const double node_h = 24.0;
    const double h_gap = 30.0;
    const double v_gap = 70.0;

    std::unordered_map<const task2::SyntaxTreeNode*, LayoutInfo> pos;

    std::function<double(const task2::SyntaxTree&, double, int)> layout = [&](const task2::SyntaxTree& node, double x, int depth) -> double {
        if (!node) return 0.0;
        double cur_y = depth * v_gap;
        if (node->children.empty()) {
            pos[node.get()] = {x, cur_y};
            return node_w;
        }
        double child_x = x;
        std::vector<double> child_centers;
        for (const auto& c : node->children) {
            double w = layout(c, child_x, depth + 1);
            child_centers.push_back(child_x + w / 2.0);
            child_x += w + h_gap;
        }
        double span = child_x - x - h_gap;
        double center = (child_centers.front() + child_centers.back()) / 2.0;
        double self_x = center - node_w / 2.0;
        pos[node.get()] = {self_x, cur_y};
        return std::max(span, node_w);
    };

    layout(root, 0.0, 0);

    double min_x = std::numeric_limits<double>::max();
    double max_x = std::numeric_limits<double>::lowest();
    double max_y = std::numeric_limits<double>::lowest();
    for (const auto& kv : pos) {
        min_x = std::min(min_x, kv.second.x);
        max_x = std::max(max_x, kv.second.x + node_w);
        max_y = std::max(max_y, kv.second.y + node_h);
    }
    double offset_x = (min_x < 0) ? -min_x + 20.0 : 20.0;
    double offset_y = 20.0;

    std::function<void(const task2::SyntaxTree&)> draw = [&](const task2::SyntaxTree& node) {
        if (!node) return;
        auto it = pos.find(node.get());
        if (it == pos.end()) return;
        double x = it->second.x + offset_x;
        double y = it->second.y + offset_y;
        QRectF rect(x, y, node_w, node_h);
        scene->addRect(rect, QPen(Qt::black), QBrush(Qt::white));
        auto text = scene->addSimpleText(QString::fromStdString(node->label));
        text->setPos(x + 4, y + 4);
        for (const auto& c : node->children) {
            auto child_it = pos.find(c.get());
            if (child_it == pos.end()) continue;
            double cx = child_it->second.x + offset_x + node_w / 2.0;
            double cy = child_it->second.y + offset_y;
            scene->addLine(x + node_w / 2.0, y + node_h, cx, cy, QPen(Qt::gray, 1.0, Qt::DashLine));
            draw(c);
        }
    };

    draw(root);
    scene->setSceneRect(0, 0, max_x - min_x + 2 * offset_x, max_y + offset_y + node_h);
    return scene;
}

bool MainWindow::LoadLexFile(const QString& path) {
    tokens_.clear();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
    QTextStream in(&f);
    QRegularExpression re("\\s+");
    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty()) continue;
        const auto parts = line.split(re, Qt::SkipEmptyParts);
        if (parts.size() < 4) continue;
        QString token_name = parts[2];
        QString lexeme = parts[3];
        std::string type;
        // Map by token name for stability.
        if (token_name == "_ID") {
            // Choose terminal name according to current grammar: Mini-C uses ID, Tiny uses identifier.
            if (grammar_ && grammar_->terminals().count("ID")) {
                type = "ID";
            } else {
                type = "identifier";
            }
        } else if (token_name == "_NUM") {
            if (grammar_ && grammar_->terminals().count("NUM")) {
                type = "NUM";
            } else {
                type = "number";
            }
        } else if (token_name == "_IF") {
            type = "if";
        } else if (token_name == "_THEN") {
            type = "then";
        } else if (token_name == "_ELSE") {
            type = "else";
        } else if (token_name == "_END") {
            type = "end";
        } else if (token_name == "_REPEAT") {
            type = "repeat";
        } else if (token_name == "_UNTIL") {
            type = "until";
        } else if (token_name == "_READ") {
            type = "read";
        } else if (token_name == "_WRITE") {
            type = "write";
        } else if (token_name == "_ASSIGN") {
            type = lexeme.toStdString();  // support both := (Tiny) and = (Mini-C)
        } else if (token_name == "_EQ") {
            type = "=";
        } else if (token_name == "_LT") {
            type = "<";
        } else if (token_name == "_GT") {
            type = ">";
        } else if (token_name == "_LE") {
            type = "<=";
        } else if (token_name == "_GE") {
            type = ">=";
        } else if (token_name == "_NE") {
            if (grammar_ && grammar_->terminals().count("!=")) {
                type = "!=";
            } else {
                type = "<>";
            }
        } else if (token_name == "_PLUS") {
            type = "+";
        } else if (token_name == "_MINUS") {
            type = "-";
        } else if (token_name == "_MULT") {
            type = "*";
        } else if (token_name == "_DIV") {
            type = "/";
        } else if (token_name == "_MOD") {
            type = "%";
        } else if (token_name == "_POW") {
            type = "^";
        } else if (token_name == "_LBRACE") {
            type = "{";
        } else if (token_name == "_RBRACE") {
            type = "}";
        } else if (token_name == "_SEMI") {
            type = ";";
        } else if (token_name == "_LPAREN") {
            type = "(";
        } else if (token_name == "_RPAREN") {
            type = ")";
        } else {
            type = lexeme.toStdString();
        }
        tokens_.push_back(Token{type, lexeme.toStdString()});
    }
    // Tiny 文法才需要过滤 else/end/until 前多余的分号；Mini-C 等保持原样。
    if (grammar_ && grammar_->terminals().count(":=")) {
        std::vector<Token> filtered;
        for (size_t i = 0; i < tokens_.size(); ++i) {
            const auto& tok = tokens_[i];
            const std::string next = (i + 1 < tokens_.size()) ? tokens_[i + 1].type : std::string(kEndMarker);
            if (tok.type == ";" && (next == "else" || next == "end" || next == "until" || next == kEndMarker)) {
                continue;  // skip redundant semicolon before else/end/until or at end
            }
            filtered.push_back(tok);
        }
        tokens_.swap(filtered);
    }
    return !tokens_.empty();
}

