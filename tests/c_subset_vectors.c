#include "../src/include/c_subset.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    const char* hello =
        "#include <stdio.h>\n"
        "int main(void) {\n"
        "    puts(\"Hello, world!\");\n"
        "    return 0;\n"
        "}\n";
    char text[256];
    int32_t result = -1;
    if (!CSubsetCompile(hello, &result, text, sizeof(text)) ||
        result != 0 || strcmp(text, "Hello, world!\n") != 0) {
        fprintf(stderr, "C subset rejected the standard Hello, world! sample\n");
        return 1;
    }

    if (!CSubsetCompile("int main(void) { return (6 * 7) - 2; }",
                        &result, text, sizeof(text)) ||
        result != 40 || text[0] != '\0') {
        fprintf(stderr, "C subset arithmetic sample failed\n");
        return 1;
    }

    const char* c_variables =
        "#include <stdio.h>\n"
        "int main(void) {\n"
        "  // integer locals and assignments\n"
        "  int answer = 40;\n"
        "  answer = answer + 2;\n"
        "  printf(\"The answer is %d\\n\", answer);\n"
        "  return answer - 42;\n"
        "}\n";
    if (!CSubsetCompile(c_variables, &result, text, sizeof(text)) ||
        result != 0 || strcmp(text, "The answer is 42\n") != 0) {
        fprintf(stderr, "C subset local variables/printf sample failed\n");
        return 1;
    }

    if (!CSubsetCompile("int main() { int x; x = 5; printf(\"%d %%\", x); return x; }",
                        &result, text, sizeof(text)) || result != 5 ||
        strcmp(text, "5 %") != 0) {
        fprintf(stderr, "C subset uninitialized local/format sample failed\n");
        return 1;
    }

    if (!CSubsetCompile("int main(void) { puts(\"quoted: \\\"hello\\\"\"); return 0; }",
                        &result, text, sizeof(text)) ||
        strcmp(text, "quoted: \"hello\"\n") != 0) {
        fprintf(stderr, "C subset escaped string handling failed\n");
        return 1;
    }
    if (CSubsetCompile("int main(void) { puts(\"bad\\q\"); return 0; }",
                       &result, text, sizeof(text))) {
        fprintf(stderr, "C subset accepted an invalid string escape\n");
        return 1;
    }
    if (CSubsetCompile("int main(void) { printf(\"%s\", 1); return 0; }",
                       &result, text, sizeof(text))) {
        fprintf(stderr, "C subset accepted an unsupported printf format\n");
        return 1;
    }
    if (CSubsetCompile("int main(void) { printf(\"%d\"); return 0; }",
                       &result, text, sizeof(text))) {
        fprintf(stderr, "C subset accepted a missing printf argument\n");
        return 1;
    }
    if (CSubsetCompile("int main(void) { return 1 / 0; }",
                       &result, text, sizeof(text))) {
        fprintf(stderr, "C subset accepted division by zero\n");
        return 1;
    }

    puts("C compiler subset Hello World and arithmetic vectors passed");
    return 0;
}
