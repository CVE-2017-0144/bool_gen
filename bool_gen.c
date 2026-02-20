#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdint.h>

static uint64_t rng_state;

static void rng_seed(uint64_t s) {
    rng_state = s ? s : 1;
    for (int i = 0; i < 20; i++) {
        rng_state ^= rng_state << 13;
        rng_state ^= rng_state >> 7;
        rng_state ^= rng_state << 17;
    }
}

static uint64_t rng_next(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return rng_state;
}

static int rng_int(int n) {
    return (int)(rng_next() % (uint64_t)n);
}

typedef enum {
    NODE_CONST,  
    NODE_VAR,    
    NODE_NOT,    
    NODE_AND,    
    NODE_OR,     
    NODE_XOR,    
    NODE_IMPL,   
    NODE_EQUIV,  
    NODE_NAND,   
    NODE_NOR,    
} NodeType;

typedef struct Node {
    NodeType type;
    int value;         
    struct Node *left;
    struct Node *right;
} Node;

static Node nodes_pool[4096];
static int nodes_used = 0;

static Node *new_node(void) {
    if (nodes_used >= 4096) { fprintf(stderr, "overflow\n"); exit(1); }
    Node *n = &nodes_pool[nodes_used++];
    n->left = n->right = NULL;
    return n;
}

static void reset_pool(void) { nodes_used = 0; }

static Node *make_const(int v) {
    Node *n = new_node();
    n->type = NODE_CONST;
    n->value = v;
    return n;
}

static Node *make_var(int idx) {
    Node *n = new_node();
    n->type = NODE_VAR;
    n->value = idx;
    return n;
}

static Node *make_binop(NodeType t, Node *l, Node *r) {
    Node *n = new_node();
    n->type = t;
    n->left = l;
    n->right = r;
    return n;
}

static const NodeType BIN_OPS[] = {
    NODE_AND, NODE_OR, NODE_XOR, NODE_IMPL, NODE_EQUIV, NODE_NAND, NODE_NOR
};
#define NUM_BIN_OPS 7

static const char *op_latex[] = {
    [NODE_AND]   = "\\wedge",
    [NODE_OR]    = "\\vee",
    [NODE_XOR]   = "\\oplus",
    [NODE_IMPL]  = "\\to",
    [NODE_EQUIV] = "\\equiv",
    [NODE_NAND]  = "\\uparrow",
    [NODE_NOR]   = "\\downarrow",
};

static Node *gen_expr(int nvars, int depth, int allow_const) {
    if (depth <= 0) {
        if (allow_const && rng_int(5) == 0) {
            return make_const(rng_int(2));
        }
        return make_var(1 + rng_int(nvars));
    }

    if (rng_int(4) == 0) {
        if (allow_const && rng_int(5) == 0)
            return make_const(rng_int(2));
        return make_var(1 + rng_int(nvars));
    }

    NodeType op = BIN_OPS[rng_int(NUM_BIN_OPS)];
    Node *left  = gen_expr(nvars, depth - 1, allow_const);
    Node *right = gen_expr(nvars, depth - 1, allow_const);
    return make_binop(op, left, right);
}

static int eval(Node *n, const int *vars) {
    if (!n) return 0;
    int l, r;
    switch (n->type) {
        case NODE_CONST: return n->value;
        case NODE_VAR:   return vars[n->value];
        case NODE_NOT:   return !eval(n->left, vars);
        default: break;
    }
    l = eval(n->left, vars);
    r = eval(n->right, vars);
    switch (n->type) {
        case NODE_AND:   return l & r;
        case NODE_OR:    return l | r;
        case NODE_XOR:   return l ^ r;
        case NODE_IMPL:  return (!l) | r;
        case NODE_EQUIV: return !(l ^ r);
        case NODE_NAND:  return !(l & r);
        case NODE_NOR:   return !(l | r);
        default: return 0;
    }
}

static void expr_to_latex(Node *n, char *buf, int bufsize) {
    if (!n) { snprintf(buf, bufsize, "?"); return; }
    char lbuf[1024], rbuf[1024];

    switch (n->type) {
        case NODE_CONST:
            snprintf(buf, bufsize, "%d", n->value);
            return;
        case NODE_VAR:
            snprintf(buf, bufsize, "X_%d", n->value);
            return;
        case NODE_NOT:
            expr_to_latex(n->left, lbuf, sizeof(lbuf));
            snprintf(buf, bufsize, "\\overline{%s}", lbuf);
            return;
        default:
            break;
    }

    expr_to_latex(n->left, lbuf, sizeof(lbuf));
    expr_to_latex(n->right, rbuf, sizeof(rbuf));
    snprintf(buf, bufsize, "(%s %s %s)", lbuf, op_latex[n->type], rbuf);
}

static int uses_var(Node *n, int var_idx) {
    if (!n) return 0;
    if (n->type == NODE_VAR) return n->value == var_idx;
    if (n->type == NODE_CONST) return 0;
    return uses_var(n->left, var_idx) || uses_var(n->right, var_idx);
}

static int count_vars_used(Node *n, int nvars) {
    int cnt = 0;
    for (int i = 1; i <= nvars; i++)
        if (uses_var(n, i)) cnt++;
    return cnt;
}

static int count_nodes(Node *n) {
    if (!n) return 0;
    if (n->type == NODE_CONST || n->type == NODE_VAR) return 1;
    return 1 + count_nodes(n->left) + count_nodes(n->right);
}

static Node *gen_good_formula(int nvars, int min_vars, int min_ops, int max_ops) {
    for (int attempt = 0; attempt < 500; attempt++) {
        reset_pool();
        int depth = (nvars <= 3) ? 2 + rng_int(2) : 2 + rng_int(3);
        Node *expr = gen_expr(nvars, depth, 1);
        int nused = count_vars_used(expr, nvars);
        int nnodes = count_nodes(expr);
        int vals[6] = {0};
        int first = eval(expr, vals);
        int all_same = 1;
        for (int mask = 1; mask < (1 << nvars); mask++) {
            for (int i = 1; i <= nvars; i++)
                vals[i] = (mask >> (nvars - i)) & 1;
            if (eval(expr, vals) != first) { all_same = 0; break; }
        }

        if (nused >= min_vars && nnodes >= min_ops && nnodes <= max_ops * 3 && !all_same)
            return expr;
    }
    reset_pool();
    return make_binop(NODE_XOR, make_var(1), make_var(2));
}

static void gen_truth_table(int table[32]) {
    for (int attempt = 0; attempt < 100; attempt++) {
        int ones = 0;
        for (int i = 0; i < 32; i++) {
            table[i] = rng_int(2);
            ones += table[i];
        }
        if (ones >= 8 && ones <= 24) return;
    }
    for (int i = 0; i < 32; i++) table[i] = rng_int(2);
}

static void build_sdnf(const int table[32], char *buf, int bufsize) {
    buf[0] = '\0';
    int first = 1;
    for (int i = 0; i < 32; i++) {
        if (!table[i]) continue;
        if (!first) strncat(buf, " \\vee ", bufsize - strlen(buf) - 1);
        strncat(buf, "(", bufsize - strlen(buf) - 1);
        for (int j = 0; j < 5; j++) {
            if (j > 0) strncat(buf, " \\wedge ", bufsize - strlen(buf) - 1);
            int bit = (i >> (4 - j)) & 1;
            char varstr[64];
            if (bit)
                snprintf(varstr, sizeof(varstr), "X_%d", j);
            else
                snprintf(varstr, sizeof(varstr), "\\overline{X_%d}", j);
            strncat(buf, varstr, bufsize - strlen(buf) - 1);
        }
        strncat(buf, ")", bufsize - strlen(buf) - 1);
        first = 0;
    }
}

static void build_sknf(const int table[32], char *buf, int bufsize) {
    buf[0] = '\0';
    int first = 1;
    for (int i = 0; i < 32; i++) {
        if (table[i]) continue; 
        if (!first) strncat(buf, " \\wedge ", bufsize - strlen(buf) - 1);
        strncat(buf, "(", bufsize - strlen(buf) - 1);
        for (int j = 0; j < 5; j++) {
            if (j > 0) strncat(buf, " \\vee ", bufsize - strlen(buf) - 1);
            int bit = (i >> (4 - j)) & 1;
            char varstr[64];
            if (bit)
                snprintf(varstr, sizeof(varstr), "\\overline{X_%d}", j);
            else
                snprintf(varstr, sizeof(varstr), "X_%d", j);
            strncat(buf, varstr, bufsize - strlen(buf) - 1);
        }
        strncat(buf, ")", bufsize - strlen(buf) - 1);
        first = 0;
    }
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <seed> [--pdf]\n", argv[0]);
        return 1;
    }

    uint64_t seed = (uint64_t)atoll(argv[1]);
    int do_pdf = 0;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--pdf") == 0) do_pdf = 1;
    }

    rng_seed(seed * 2654435761ULL + 0x9E3779B97F4A7C15ULL);

    Node *expr1a = gen_good_formula(3, 2, 3, 9);
    char latex1a[2048];
    expr_to_latex(expr1a, latex1a, sizeof(latex1a));

    int tt1a[8];
    {
        int vars[6] = {0};
        for (int mask = 0; mask < 8; mask++) {
            vars[1] = (mask >> 2) & 1;
            vars[2] = (mask >> 1) & 1;
            vars[3] = mask & 1;
            tt1a[mask] = eval(expr1a, vars);
        }
    }

    reset_pool();
    rng_seed(seed * 6364136223846793005ULL + 1442695040888963407ULL);
    for (int i = 0; i < 10; i++) rng_next();

    Node *expr1b = gen_good_formula(5, 3, 5, 14);
    char latex1b[4096];
    expr_to_latex(expr1b, latex1b, sizeof(latex1b));

    int tt1b[32];
    {
        int vars[6] = {0};
        for (int mask = 0; mask < 32; mask++) {
            vars[1] = (mask >> 4) & 1;
            vars[2] = (mask >> 3) & 1;
            vars[3] = (mask >> 2) & 1;
            vars[4] = (mask >> 1) & 1;
            vars[5] = mask & 1;
            tt1b[mask] = eval(expr1b, vars);
        }
    }

    rng_seed(seed * 3935559000370003845ULL + 2691343689449507681ULL);
    for (int i = 0; i < 10; i++) rng_next();

    int tt2[32];
    gen_truth_table(tt2);

    char sdnf_buf[16384], sknf_buf[16384];
    build_sdnf(tt2, sdnf_buf, sizeof(sdnf_buf));
    build_sknf(tt2, sknf_buf, sizeof(sknf_buf));

    char filename[256];
    snprintf(filename, sizeof(filename), "variant_%llu.tex", (unsigned long long)seed);

    FILE *f = fopen(filename, "w");
    if (!f) { perror("fopen"); return 1; }

    fprintf(f,
        "\\documentclass[12pt,a4paper]{article}\n"
        "\\usepackage[T2A]{fontenc}\n"
        "\\usepackage[utf8]{inputenc}\n"
        "\\usepackage[russian]{babel}\n"
        "\\usepackage{amsmath,amssymb}\n"
        "\\usepackage{geometry}\n"
        "\\geometry{left=2cm,right=2cm,top=1.8cm,bottom=2cm}\n"
        "\\usepackage{array}\n"
        "\\usepackage{booktabs}\n"
        "\\usepackage{fancyhdr}\n"
        "\\usepackage{tcolorbox}\n"
        "\\usepackage{xcolor}\n"
        "\n"
        "\\definecolor{taskbg}{RGB}{232,245,233}\n"
        "\\definecolor{taskframe}{RGB}{46,125,50}\n"
        "\\definecolor{answerbg}{RGB}{232,240,254}\n"
        "\\definecolor{answerframe}{RGB}{30,90,180}\n"
        "\\definecolor{headrule}{RGB}{50,50,50}\n"
        "\n"
        "\\tcbset{\n"
        "  taskbox/.style={\n"
        "    colback=taskbg,\n"
        "    colframe=taskframe,\n"
        "    fonttitle=\\bfseries,\n"
        "    boxrule=0.8pt,\n"
        "    arc=3pt,\n"
        "    left=8pt, right=8pt, top=6pt, bottom=6pt,\n"
        "  },\n"
        "  answerbox/.style={\n"
        "    colback=answerbg,\n"
        "    colframe=answerframe,\n"
        "    fonttitle=\\bfseries,\n"
        "    boxrule=0.8pt,\n"
        "    arc=3pt,\n"
        "    left=8pt, right=8pt, top=6pt, bottom=6pt,\n"
        "  }\n"
        "}\n"
        "\n"
        "\\pagestyle{fancy}\n"
        "\\fancyhf{}\n"
        "\\fancyhead[L]{\\textsc{Дискретная математика}}\n"
        "\\fancyhead[R]{\\textsc{Булева алгебра}}\n"
        "\\renewcommand{\\headrulewidth}{1.2pt}\n"
        "\\renewcommand{\\headrule}{\\hbox to\\headwidth{\\color{headrule}\\leaders\\hrule height \\headrulewidth\\hfill}}\n"
        "\\fancyfoot[C]{\\thepage}\n"
        "\n"
        "\\begin{document}\n"
        "\n"
    );

    fprintf(f,
        "\\begin{center}\n"
        "{\\LARGE\\bfseries Вариант \\textnumero\\,%llu}\\\\[8pt]\n"
        "{\\small Правила оценивания: 1.а), 2.а) $\\to$ <<+>>\\quad|\\quad 1.б), 2.б), 2.в) $\\to$ <<+>>}\n"
        "\\end{center}\n"
        "\\vspace{6pt}\n"
        "\\noindent\\rule{\\textwidth}{0.4pt}\n"
        "\\vspace{12pt}\n\n",
        (unsigned long long)seed
    );

    fprintf(f,
        "\\section*{Задание 1}\n"
        "Дана формула, построить таблицу истинности.\n\n"
    );

    fprintf(f,
        "\\begin{tcolorbox}[taskbox, title=1а \\;(3 переменные)]\n"
        "$$f(X_1,\\, X_2,\\, X_3) = %s$$\n"
        "\\end{tcolorbox}\n"
        "\\vspace{10pt}\n\n",
        latex1a
    );

    fprintf(f,
        "\\begin{tcolorbox}[taskbox, title=1б \\;(5 переменных)]\n"
        "$$f(X_1,\\, X_2,\\, X_3,\\, X_4,\\, X_5) = %s$$\n"
        "\\end{tcolorbox}\n\n",
        latex1b
    );

    fprintf(f, "\\newpage\n\n");

    fprintf(f,
        "\\section*{Задание 2}\n"
        "Дана таблица истинности, построить формулу.\n\n"
    );

    fprintf(f,
        "\\begin{center}\n"
        "\\renewcommand{\\arraystretch}{1.15}\n"
        "\\begin{tabular}{ccccc|c}\n"
        "\\toprule\n"
        "$X_0$ & $X_1$ & $X_2$ & $X_3$ & $X_4$ & $f$ \\\\\n"
        "\\midrule\n"
    );

    for (int i = 0; i < 32; i++) {
        fprintf(f, "%d & %d & %d & %d & %d & %d \\\\\n",
            (i >> 4) & 1, (i >> 3) & 1, (i >> 2) & 1,
            (i >> 1) & 1, i & 1, tt2[i]);
    }

    fprintf(f,
        "\\bottomrule\n"
        "\\end{tabular}\n"
        "\\end{center}\n\n"
    );

    fprintf(f,
        "\\begin{tcolorbox}[taskbox, title=Требуется]\n"
        "\\begin{itemize}\n"
        "  \\item[а)] Любая формула.\n"
        "  \\item[б)] СКНФ.\n"
        "  \\item[в)] СДНФ.\n"
        "\\end{itemize}\n"
        "\\end{tcolorbox}\n\n"
    );

    fprintf(f, "\\newpage\n");
    fprintf(f,
        "\\begin{center}\n"
        "{\\LARGE\\bfseries Ответы (ключ)}\\\\[4pt]\n"
        "{\\small Вариант \\textnumero\\,%llu}\n"
        "\\end{center}\n"
        "\\vspace{6pt}\n"
        "\\noindent\\rule{\\textwidth}{0.4pt}\n"
        "\\vspace{12pt}\n\n",
        (unsigned long long)seed
    );

    fprintf(f,
        "\\begin{tcolorbox}[answerbox, title=Задание 1а --- таблица истинности]\n"
        "\\begin{center}\n"
        "\\renewcommand{\\arraystretch}{1.15}\n"
        "\\begin{tabular}{ccc|c}\n"
        "\\toprule\n"
        "$X_1$ & $X_2$ & $X_3$ & $f$ \\\\\n"
        "\\midrule\n"
    );
    for (int i = 0; i < 8; i++) {
        fprintf(f, "%d & %d & %d & %d \\\\\n",
            (i >> 2) & 1, (i >> 1) & 1, i & 1, tt1a[i]);
    }
    fprintf(f,
        "\\bottomrule\n"
        "\\end{tabular}\n"
        "\\end{center}\n"
        "\\end{tcolorbox}\n"
        "\\vspace{10pt}\n\n"
    );

    fprintf(f,
        "\\begin{tcolorbox}[answerbox, title=Задание 1б --- таблица истинности]\n"
        "\\begin{center}\n"
        "\\renewcommand{\\arraystretch}{1.15}\n"
        "\\begin{tabular}{ccccc|c}\n"
        "\\toprule\n"
        "$X_1$ & $X_2$ & $X_3$ & $X_4$ & $X_5$ & $f$ \\\\\n"
        "\\midrule\n"
    );
    for (int i = 0; i < 32; i++) {
        fprintf(f, "%d & %d & %d & %d & %d & %d \\\\\n",
            (i >> 4) & 1, (i >> 3) & 1, (i >> 2) & 1,
            (i >> 1) & 1, i & 1, tt1b[i]);
    }
    fprintf(f,
        "\\bottomrule\n"
        "\\end{tabular}\n"
        "\\end{center}\n"
        "\\end{tcolorbox}\n"
        "\\vspace{10pt}\n\n"
    );

    fprintf(f,
        "\\begin{tcolorbox}[answerbox, title=Задание 2в --- СДНФ]\n"
        "$f = %s$\n"
        "\\end{tcolorbox}\n"
        "\\vspace{10pt}\n\n",
        sdnf_buf
    );

    fprintf(f,
        "\\begin{tcolorbox}[answerbox, title=Задание 2б --- СКНФ]\n"
        "$f = %s$\n"
        "\\end{tcolorbox}\n\n",
        sknf_buf
    );

    fprintf(f, "\\end{document}\n");
    fclose(f);

    printf("Generated: %s\n", filename);


    if (do_pdf) {
        char cmd[512];
        snprintf(cmd, sizeof(cmd),
            "pdflatex -interaction=nonstopmode -halt-on-error \"%s\" >/dev/null 2>&1", filename);
        int ret = system(cmd);
        if (ret == 0) {
            char pdfname[256];
            snprintf(pdfname, sizeof(pdfname), "variant_%llu.pdf", (unsigned long long)seed);
            printf("Compiled:  %s\n", pdfname);
        } else {
            fprintf(stderr, "pdflatex compilation failed (exit %d).\n", ret);
            fprintf(stderr, ".tex file is still available.\n");
        }
    }

    return 0;
}
