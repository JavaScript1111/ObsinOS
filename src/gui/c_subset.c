#include "../include/c_subset.h"
#include "../include/rtl.h"

#define CSUBSET_MAX_SOURCE 1024U
#define CSUBSET_MAX_VARIABLES 16U
#define CSUBSET_MAX_NAME 31U
#define CSUBSET_MAX_FORMAT 256U
#define CSUBSET_MAX_ARGUMENTS 16U

typedef struct {
    char name[CSUBSET_MAX_NAME + 1U];
    int32_t value;
} C_SUBSET_VARIABLE;

typedef struct {
    const char* p;
    uint32_t recursion_depth;
    C_SUBSET_VARIABLE variables[CSUBSET_MAX_VARIABLES];
    size_t variable_count;
    char* output;
    size_t output_size;
    size_t output_length;
    bool returned;
    int32_t return_value;
} C_SUBSET_PARSER;

static void csubset_skip_space(C_SUBSET_PARSER* parser) {
    for (;;) {
        while (*parser->p == ' ' || *parser->p == '\t' ||
               *parser->p == '\r' || *parser->p == '\n') parser->p++;
        if (parser->p[0] == '/' && parser->p[1] == '/') {
            parser->p += 2;
            while (*parser->p && *parser->p != '\n') parser->p++;
            continue;
        }
        if (parser->p[0] == '/' && parser->p[1] == '*') {
            parser->p += 2;
            while (*parser->p && !(parser->p[0] == '*' && parser->p[1] == '/'))
                parser->p++;
            if (*parser->p) parser->p += 2;
            else return;
            continue;
        }
        return;
    }
}

static bool csubset_word(C_SUBSET_PARSER* parser, const char* word) {
    csubset_skip_space(parser);
    size_t n = strlen(word);
    for (size_t i = 0; i < n; ++i) {
        if (parser->p[i] == '\0' || parser->p[i] != word[i]) return false;
    }
    char next = parser->p[n];
    if ((next >= 'a' && next <= 'z') || (next >= 'A' && next <= 'Z') ||
        (next >= '0' && next <= '9') || next == '_') return false;
    parser->p += n;
    return true;
}

static bool csubset_char(C_SUBSET_PARSER* parser, char ch) {
    csubset_skip_space(parser);
    if (*parser->p != ch) return false;
    parser->p++;
    return true;
}

static bool csubset_identifier(C_SUBSET_PARSER* parser, char* name,
                               size_t name_size) {
    csubset_skip_space(parser);
    char ch = *parser->p;
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_'))
        return false;
    size_t length = 0;
    do {
        if (length + 1 >= name_size) return false;
        name[length++] = *parser->p++;
        ch = *parser->p;
    } while ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
             (ch >= '0' && ch <= '9') || ch == '_');
    name[length] = '\0';
    return true;
}

static int csubset_find_variable(const C_SUBSET_PARSER* parser, const char* name) {
    for (size_t i = 0; i < parser->variable_count; ++i)
        if (strcmp(parser->variables[i].name, name) == 0) return (int)i;
    return -1;
}

static bool csubset_expression(C_SUBSET_PARSER* parser, int64_t* value);

static bool csubset_primary(C_SUBSET_PARSER* parser, int64_t* value) {
    csubset_skip_space(parser);
    if (csubset_char(parser, '(')) {
        if (parser->recursion_depth >= 32U) return false;
        parser->recursion_depth++;
        bool valid = csubset_expression(parser, value) && csubset_char(parser, ')');
        parser->recursion_depth--;
        return valid;
    }
    if (*parser->p >= '0' && *parser->p <= '9') {
        int64_t n = 0;
        while (*parser->p >= '0' && *parser->p <= '9') {
            int64_t digit = *parser->p - '0';
            if (n > (INT32_MAX - digit) / 10) return false;
            n = n * 10 + digit;
            parser->p++;
        }
        *value = n;
        return true;
    }
    char name[CSUBSET_MAX_NAME + 1U];
    if (!csubset_identifier(parser, name, sizeof(name))) return false;
    int index = csubset_find_variable(parser, name);
    if (index < 0) return false;
    *value = parser->variables[index].value;
    return true;
}

static bool csubset_factor(C_SUBSET_PARSER* parser, int64_t* value) {
    csubset_skip_space(parser);
    if (*parser->p == '+' || *parser->p == '-') {
        if (parser->recursion_depth >= 32U) return false;
        char sign = *parser->p++;
        parser->recursion_depth++;
        bool valid = csubset_factor(parser, value);
        parser->recursion_depth--;
        if (!valid) return false;
        if (sign == '-') *value = -*value;
        return true;
    }
    return csubset_primary(parser, value);
}

static bool csubset_term(C_SUBSET_PARSER* parser, int64_t* value) {
    if (!csubset_factor(parser, value)) return false;
    for (;;) {
        csubset_skip_space(parser);
        char op = *parser->p;
        if (op != '*' && op != '/') return true;
        parser->p++;
        int64_t rhs;
        if (!csubset_factor(parser, &rhs)) return false;
        if (op == '*') *value *= rhs;
        else {
            if (rhs == 0 || (*value == INT32_MIN && rhs == -1)) return false;
            *value /= rhs;
        }
        if (*value < INT32_MIN || *value > INT32_MAX) return false;
    }
}

static bool csubset_expression(C_SUBSET_PARSER* parser, int64_t* value) {
    if (!csubset_term(parser, value)) return false;
    for (;;) {
        csubset_skip_space(parser);
        char op = *parser->p;
        if (op != '+' && op != '-') return true;
        parser->p++;
        int64_t rhs;
        if (!csubset_term(parser, &rhs)) return false;
        if (op == '+') *value += rhs;
        else *value -= rhs;
        if (*value < INT32_MIN || *value > INT32_MAX) return false;
    }
}

static bool csubset_append_char(C_SUBSET_PARSER* parser, char ch) {
    if (!parser->output || parser->output_length + 1U >= parser->output_size)
        return false;
    parser->output[parser->output_length++] = ch;
    parser->output[parser->output_length] = '\0';
    return true;
}

static bool csubset_append_text(C_SUBSET_PARSER* parser, const char* text) {
    while (*text) if (!csubset_append_char(parser, *text++)) return false;
    return true;
}

static bool csubset_append_integer(C_SUBSET_PARSER* parser, int32_t value) {
    char digits[11];
    size_t count = 0;
    uint32_t magnitude;
    if (value < 0) {
        if (!csubset_append_char(parser, '-')) return false;
        magnitude = (uint32_t)(-(int64_t)value);
    } else magnitude = (uint32_t)value;
    do {
        digits[count++] = (char)('0' + magnitude % 10U);
        magnitude /= 10U;
    } while (magnitude);
    while (count) if (!csubset_append_char(parser, digits[--count])) return false;
    return true;
}

static bool csubset_string_literal(C_SUBSET_PARSER* parser, char* output,
                                   size_t output_size) {
    if (!output || output_size == 0 || !csubset_char(parser, '"')) return false;
    size_t length = 0;
    while (*parser->p && *parser->p != '"') {
        unsigned char ch = (unsigned char)*parser->p++;
        if (ch == '\\') {
            ch = (unsigned char)*parser->p++;
            if (ch == 'n') ch = '\n';
            else if (ch == 't') ch = '\t';
            else if (ch != '\\' && ch != '"' && ch != '%') return false;
        }
        if ((ch < 0x20 && ch != '\n' && ch != '\t') || ch > 0x7E ||
            length + 1U >= output_size) return false;
        output[length++] = (char)ch;
    }
    if (*parser->p != '"') return false;
    parser->p++;
    output[length] = '\0';
    return true;
}

static bool csubset_print_format(C_SUBSET_PARSER* parser) {
    char format[CSUBSET_MAX_FORMAT];
    int32_t arguments[CSUBSET_MAX_ARGUMENTS];
    size_t argument_count = 0;
    if (!csubset_string_literal(parser, format, sizeof(format))) return false;
    if (csubset_char(parser, ',')) {
        do {
            int64_t value;
            if (argument_count == CSUBSET_MAX_ARGUMENTS ||
                !csubset_expression(parser, &value)) return false;
            arguments[argument_count++] = (int32_t)value;
        } while (csubset_char(parser, ','));
    }
    if (!csubset_char(parser, ')') || !csubset_char(parser, ';')) return false;

    size_t arg = 0;
    for (size_t i = 0; format[i]; ++i) {
        if (format[i] != '%') {
            if (!csubset_append_char(parser, format[i])) return false;
            continue;
        }
        char specifier = format[++i];
        if (specifier == '%') {
            if (!csubset_append_char(parser, '%')) return false;
        } else if (specifier == 'd' || specifier == 'i') {
            if (arg == argument_count ||
                !csubset_append_integer(parser, arguments[arg++])) return false;
        } else return false;
    }
    return arg == argument_count;
}

static bool csubset_stdio_include(C_SUBSET_PARSER* parser) {
    csubset_skip_space(parser);
    if (strncmp(parser->p, "#include", 8) != 0) return true;
    parser->p += 8;
    csubset_skip_space(parser);
    if (strncmp(parser->p, "<stdio.h>", 9) != 0) return false;
    parser->p += 9;
    csubset_skip_space(parser);
    return true;
}

static bool csubset_statement(C_SUBSET_PARSER* parser) {
    csubset_skip_space(parser);
    if (csubset_word(parser, "int")) {
        char name[CSUBSET_MAX_NAME + 1U];
        if (!csubset_identifier(parser, name, sizeof(name)) ||
            parser->variable_count == CSUBSET_MAX_VARIABLES ||
            csubset_find_variable(parser, name) >= 0) return false;
        int64_t initial = 0;
        if (csubset_char(parser, '=') && !csubset_expression(parser, &initial))
            return false;
        if (initial < INT32_MIN || initial > INT32_MAX ||
            !csubset_char(parser, ';')) return false;
        C_SUBSET_VARIABLE* variable = &parser->variables[parser->variable_count++];
        strcpy(variable->name, name);
        variable->value = (int32_t)initial;
        return true;
    }
    if (csubset_word(parser, "puts")) {
        char text[CSUBSET_MAX_FORMAT];
        if (!csubset_char(parser, '(') ||
            !csubset_string_literal(parser, text, sizeof(text)) ||
            !csubset_char(parser, ')') || !csubset_char(parser, ';') ||
            !csubset_append_text(parser, text) ||
            !csubset_append_char(parser, '\n')) return false;
        return true;
    }
    if (csubset_word(parser, "printf")) {
        if (!csubset_char(parser, '(')) return false;
        return csubset_print_format(parser);
    }
    if (csubset_word(parser, "return")) {
        int64_t value;
        if (!csubset_expression(parser, &value) ||
            value < INT32_MIN || value > INT32_MAX ||
            !csubset_char(parser, ';')) return false;
        parser->return_value = (int32_t)value;
        parser->returned = true;
        return true;
    }

    char name[CSUBSET_MAX_NAME + 1U];
    if (!csubset_identifier(parser, name, sizeof(name))) return false;
    int index = csubset_find_variable(parser, name);
    int64_t value;
    if (index < 0 || !csubset_char(parser, '=') ||
        !csubset_expression(parser, &value) || value < INT32_MIN ||
        value > INT32_MAX || !csubset_char(parser, ';')) return false;
    parser->variables[index].value = (int32_t)value;
    return true;
}

bool CSubsetCompile(const char* source, int32_t* result,
                    char* output_text, size_t output_text_size) {
    if (!output_text || output_text_size == 0) return false;
    output_text[0] = '\0';
    if (!source || !result) return false;
    size_t source_length = 0;
    while (source_length <= CSUBSET_MAX_SOURCE && source[source_length] != '\0')
        source_length++;
    if (source_length > CSUBSET_MAX_SOURCE) return false;

    C_SUBSET_PARSER parser = { .p = source, .recursion_depth = 0,
        .variable_count = 0, .output = output_text,
        .output_size = output_text_size, .output_length = 0,
        .returned = false, .return_value = 0 };
    if (!csubset_stdio_include(&parser) ||
        !csubset_word(&parser, "int") || !csubset_word(&parser, "main") ||
        !csubset_char(&parser, '(')) return false;
    csubset_skip_space(&parser);
    if (csubset_word(&parser, "void")) csubset_skip_space(&parser);
    if (!csubset_char(&parser, ')') || !csubset_char(&parser, '{')) return false;

    for (size_t statements = 0; statements < 64U && !parser.returned; ++statements)
        if (!csubset_statement(&parser)) return false;
    if (!parser.returned || !csubset_char(&parser, '}')) return false;
    csubset_skip_space(&parser);
    if (*parser.p != '\0') return false;
    *result = parser.return_value;
    return true;
}
