/*
 * Mini Compiler (2021)
 * Compiles a tiny language ("MiniLang") to bytecode for a stack machine,
 * then runs it. Phases: lexer -> recursive-descent parser/code generator -> VM.
 *
 * MiniLang:
 *   let x = 10;
 *   while (x > 0) { print x; x = x - 1; }
 *   if (x == 0) { print 100; } else { print 200; }
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- Lexer ---------- */
typedef enum {
    T_NUM, T_ID, T_LET, T_PRINT, T_IF, T_ELSE, T_WHILE,
    T_PLUS, T_MINUS, T_STAR, T_SLASH, T_LT, T_GT, T_EQEQ, T_ASSIGN,
    T_LPAREN, T_RPAREN, T_LBRACE, T_RBRACE, T_SEMI, T_EOF
} TokType;

typedef struct { TokType type; int value; char name[32]; int line; } Token;

static const char *src;
static int line_no = 1;
static Token tok;

static void error(const char *msg) {
    fprintf(stderr, "Error (line %d): %s\n", tok.line, msg);
    exit(1);
}

static void next_token(void) {
    while (*src) {
        if (*src == '\n') { line_no++; src++; }
        else if (isspace((unsigned char)*src)) src++;
        else if (*src == '#') { while (*src && *src != '\n') src++; }
        else break;
    }
    tok.line = line_no;
    if (!*src) { tok.type = T_EOF; return; }
    if (isdigit((unsigned char)*src)) {
        tok.type = T_NUM; tok.value = (int)strtol(src, (char **)&src, 10); return;
    }
    if (isalpha((unsigned char)*src)) {
        int n = 0;
        while (isalnum((unsigned char)*src) && n < 31) tok.name[n++] = *src++;
        tok.name[n] = '\0';
        if (!strcmp(tok.name, "let")) tok.type = T_LET;
        else if (!strcmp(tok.name, "print")) tok.type = T_PRINT;
        else if (!strcmp(tok.name, "if")) tok.type = T_IF;
        else if (!strcmp(tok.name, "else")) tok.type = T_ELSE;
        else if (!strcmp(tok.name, "while")) tok.type = T_WHILE;
        else tok.type = T_ID;
        return;
    }
    char c = *src++;
    switch (c) {
        case '+': tok.type = T_PLUS; return;
        case '-': tok.type = T_MINUS; return;
        case '*': tok.type = T_STAR; return;
        case '/': tok.type = T_SLASH; return;
        case '<': tok.type = T_LT; return;
        case '>': tok.type = T_GT; return;
        case '(': tok.type = T_LPAREN; return;
        case ')': tok.type = T_RPAREN; return;
        case '{': tok.type = T_LBRACE; return;
        case '}': tok.type = T_RBRACE; return;
        case ';': tok.type = T_SEMI; return;
        case '=':
            if (*src == '=') { src++; tok.type = T_EQEQ; } else tok.type = T_ASSIGN;
            return;
    }
    error("unexpected character");
}

static void expect(TokType t, const char *what) {
    if (tok.type != t) { char m[64]; snprintf(m, sizeof m, "expected %s", what); error(m); }
    next_token();
}

/* ---------- Symbol table ---------- */
#define MAX_VARS 64
static char vars[MAX_VARS][32];
static int nvars = 0;

static int lookup(const char *name, int create) {
    for (int i = 0; i < nvars; i++) if (!strcmp(vars[i], name)) return i;
    if (!create) error("undeclared variable");
    if (nvars == MAX_VARS) error("too many variables");
    strcpy(vars[nvars], name);
    return nvars++;
}

/* ---------- Code generation ---------- */
typedef enum { OP_PUSH, OP_LOAD, OP_STORE, OP_ADD, OP_SUB, OP_MUL, OP_DIV,
               OP_LT, OP_GT, OP_EQ, OP_JMP, OP_JZ, OP_PRINT, OP_HALT } OpCode;
static const char *op_names[] = { "PUSH", "LOAD", "STORE", "ADD", "SUB", "MUL", "DIV",
                                  "LT", "GT", "EQ", "JMP", "JZ", "PRINT", "HALT" };

#define MAX_CODE 4096
static int code[MAX_CODE];
static int pc = 0;

static int emit(int v) { if (pc >= MAX_CODE) error("program too large"); code[pc] = v; return pc++; }

/* ---------- Parser (recursive descent) ----------
 * statement  -> let ID = expr ; | ID = expr ; | print expr ;
 *             | if ( expr ) block [else block] | while ( expr ) block
 * expr       -> additive [(< | > | ==) additive]
 * additive   -> term {(+|-) term}
 * term       -> factor {(*|/) factor}
 * factor     -> NUM | ID | ( expr ) | - factor
 */
static void expr(void);

static void factor(void) {
    if (tok.type == T_NUM) { emit(OP_PUSH); emit(tok.value); next_token(); }
    else if (tok.type == T_ID) { emit(OP_LOAD); emit(lookup(tok.name, 0)); next_token(); }
    else if (tok.type == T_LPAREN) { next_token(); expr(); expect(T_RPAREN, "')'"); }
    else if (tok.type == T_MINUS) { next_token(); emit(OP_PUSH); emit(0); factor(); emit(OP_SUB); }
    else error("expected expression");
}

static void term(void) {
    factor();
    while (tok.type == T_STAR || tok.type == T_SLASH) {
        TokType op = tok.type; next_token(); factor();
        emit(op == T_STAR ? OP_MUL : OP_DIV);
    }
}

static void additive(void) {
    term();
    while (tok.type == T_PLUS || tok.type == T_MINUS) {
        TokType op = tok.type; next_token(); term();
        emit(op == T_PLUS ? OP_ADD : OP_SUB);
    }
}

static void expr(void) {
    additive();
    if (tok.type == T_LT || tok.type == T_GT || tok.type == T_EQEQ) {
        TokType op = tok.type; next_token(); additive();
        emit(op == T_LT ? OP_LT : op == T_GT ? OP_GT : OP_EQ);
    }
}

static void statement(void);

static void block(void) {
    expect(T_LBRACE, "'{'");
    while (tok.type != T_RBRACE && tok.type != T_EOF) statement();
    expect(T_RBRACE, "'}'");
}

static void statement(void) {
    if (tok.type == T_LET || tok.type == T_ID) {
        int create = tok.type == T_LET;
        if (create) next_token();
        if (tok.type != T_ID) error("expected variable name");
        int slot = lookup(tok.name, create);
        next_token();
        expect(T_ASSIGN, "'='");
        expr();
        emit(OP_STORE); emit(slot);
        expect(T_SEMI, "';'");
    } else if (tok.type == T_PRINT) {
        next_token(); expr(); emit(OP_PRINT); expect(T_SEMI, "';'");
    } else if (tok.type == T_IF) {
        next_token(); expect(T_LPAREN, "'('"); expr(); expect(T_RPAREN, "')'");
        emit(OP_JZ); int jz = emit(0);
        block();
        if (tok.type == T_ELSE) {
            emit(OP_JMP); int jend = emit(0);
            code[jz] = pc;
            next_token(); block();
            code[jend] = pc;
        } else {
            code[jz] = pc;
        }
    } else if (tok.type == T_WHILE) {
        int start = pc;
        next_token(); expect(T_LPAREN, "'('"); expr(); expect(T_RPAREN, "')'");
        emit(OP_JZ); int jz = emit(0);
        block();
        emit(OP_JMP); emit(start);
        code[jz] = pc;
    } else {
        error("unknown statement");
    }
}

/* ---------- Virtual machine ---------- */
static void run(void) {
    int stack[256], sp = 0, mem[MAX_VARS] = {0}, ip = 0;
    for (;;) {
        int op = code[ip++];
        switch (op) {
            case OP_PUSH: stack[sp++] = code[ip++]; break;
            case OP_LOAD: stack[sp++] = mem[code[ip++]]; break;
            case OP_STORE: mem[code[ip++]] = stack[--sp]; break;
            case OP_ADD: sp--; stack[sp - 1] += stack[sp]; break;
            case OP_SUB: sp--; stack[sp - 1] -= stack[sp]; break;
            case OP_MUL: sp--; stack[sp - 1] *= stack[sp]; break;
            case OP_DIV:
                sp--;
                if (!stack[sp]) { fprintf(stderr, "Runtime error: division by zero\n"); exit(1); }
                stack[sp - 1] /= stack[sp];
                break;
            case OP_LT: sp--; stack[sp - 1] = stack[sp - 1] < stack[sp]; break;
            case OP_GT: sp--; stack[sp - 1] = stack[sp - 1] > stack[sp]; break;
            case OP_EQ: sp--; stack[sp - 1] = stack[sp - 1] == stack[sp]; break;
            case OP_JMP: ip = code[ip]; break;
            case OP_JZ: { int t = code[ip++]; if (!stack[--sp]) ip = t; break; }
            case OP_PRINT: printf("%d\n", stack[--sp]); break;
            case OP_HALT: return;
        }
    }
}

static void disassemble(void) {
    for (int i = 0; i < pc;) {
        int op = code[i];
        printf("%04d  %-6s", i, op_names[op]);
        i++;
        if (op == OP_PUSH || op == OP_LOAD || op == OP_STORE || op == OP_JMP || op == OP_JZ)
            printf(" %d", code[i++]);
        printf("\n");
    }
}

static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); exit(1); }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *buf = malloc((size_t)n + 1);
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { perror("read"); exit(1); }
    buf[n] = '\0';
    fclose(f);
    return buf;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "Usage: %s file.ml [--bytecode]\n", argv[0]); return 1; }
    char *text = read_file(argv[1]);
    src = text;
    next_token();
    while (tok.type != T_EOF) statement();
    emit(OP_HALT);
    if (argc > 2 && !strcmp(argv[2], "--bytecode")) disassemble();
    else run();
    free(text);
    return 0;
}
