#include "errors.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

typedef enum {
    ERROR_CATEGORY_NONE,
    ERROR_CATEGORY_SYNTAX,
    ERROR_CATEGORY_SEMANTIC
} ErrorCategory;

typedef struct {
    const char *format;
    ErrorCategory category;
} ErrorDefinition;

int syn_errors = 0;
int sem_errors = 0;

static const ErrorDefinition error_definitions[COMPILER_ERROR_COUNT] = {
    [ERROR_MISSING_SOURCE_FILE] = {
        "Missing source file name. Exiting with error status %d. \n",
        ERROR_CATEGORY_NONE
    },
    [ERROR_TOO_MANY_COMMAND_LINE_ARGUMENTS] = {
        "Too many arguments.\n", ERROR_CATEGORY_NONE
    },
    [ERROR_OPEN_SOURCE_FILE] = {
        "Couldn't open source file '%s': %s\n", ERROR_CATEGORY_NONE
    },
    [ERROR_MEMORY_ALLOCATION] = {
        "Error: memory allocation failed.\n", ERROR_CATEGORY_NONE
    },
    [ERROR_CREATE_TEMP_FILE] = {
        "Error: could not create temporary file: %s\n", ERROR_CATEGORY_NONE
    },
    [ERROR_OPEN_TEMP_FILE] = {
        "Error: could not open temporary file: %s\n", ERROR_CATEGORY_NONE
    },
    [ERROR_TRAILING_INPUT] = {
        "Syntax error: unexpected input after the program.\n",
        ERROR_CATEGORY_SYNTAX
    },
    [ERROR_READ_SOURCE_FILE] = {
        "Error while reading the source file.\n", ERROR_CATEGORY_NONE
    },
    [ERROR_COMPILATION_SUMMARY] = {
        "\nCompilation finished with errors:\n"
        "  Syntax errors: %d\n"
        "  Semantic errors: %d\n"
        "  Total errors: %d\n",
        ERROR_CATEGORY_NONE
    },
    [ERROR_WRITE_OUTPUT_FILE] = {
        "Error while writing the generated code.\n", ERROR_CATEGORY_NONE
    },
    [ERROR_CLOSE_OUTPUT_FILE] = {
        "Error while closing the temporary output file.\n", ERROR_CATEGORY_NONE
    },
    [ERROR_CLOSE_SOURCE_FILE] = {
        "Error while closing the source file.\n", ERROR_CATEGORY_NONE
    },
    [ERROR_PUBLISH_OUTPUT_FILE] = {
        "Error while publishing the output file '%s': %s\n",
        ERROR_CATEGORY_NONE
    },
    [ERROR_COMPILATION_FAILED] = {
        "Compilation failed. No code was published.\n", ERROR_CATEGORY_NONE
    },
    [ERROR_UNTERMINATED_COMMENT] = {
        "Error -5: comment not closed (read EOF)", ERROR_CATEGORY_SYNTAX
    },
    [ERROR_INVALID_LEXICAL_SCOPE] = {
        "internal error: invalid lexical scope for memory access\n",
        ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_NON_ANCESTOR_SCOPE] = {
        "internal error: target scope is not an ancestor\n",
        ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_SCOPE_TABLE_OVERFLOW] = {
        "scope table overflow\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_REDECLARATION] = {
        "redeclaration of '%s' at line %d\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_SYMBOL_TABLE_OVERFLOW] = {
        "symbol table overflow\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_SUBPROGRAM_REDECLARATION] = {
        "redeclaration of subprogram '%s' at line %d\n",
        ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_BLOCK_WITHOUT_SCOPE] = {
        "internal error: block has no activation scope\n",
        ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_LOCAL_ALLOCATION] = {
        "unable to allocate local variable '%s'\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_PARAMETER_ALLOCATION] = {
        "unable to allocate parameter '%s'\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_TOO_MANY_PARAMETERS] = {
        "too many parameters in subprogram '%s'\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_INVALID_SUBPROGRAM_CALL] = {
        "cannot generate call to an invalid subprogram\n",
        ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_VAR_ARGUMENT_NEEDS_VARIABLE] = {
        "VAR argument %d of '%s' must be a variable\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_VAR_ARGUMENT_NOT_VARIABLE] = {
        "VAR argument '%s' is not a variable\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_VAR_ARGUMENT_TYPE_MISMATCH] = {
        "type mismatch for VAR argument '%s' of '%s'\n",
        ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_ARGUMENT_TYPE_MISMATCH] = {
        "type mismatch for argument %d of '%s'\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_UNSUPPORTED_PARAMETER_TYPE] = {
        "unsupported parameter type in '%s'\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_TOO_MANY_ARGUMENTS] = {
        "too many arguments for '%s'\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_TOO_FEW_ARGUMENTS] = {
        "too few arguments for '%s'\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_UNDEFINED_IDENTIFIER] = {
        "%s not defined in present lexical level %d\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_NOT_ASSIGNABLE] = {
        "'%s' is not assignable\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_INVALID_ASSIGNMENT_EXPRESSION] = {
        "%s cannot receive an expression of invalid type\n",
        ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_ASSIGNMENT_TYPE_MISMATCH] = {
        "type mismatch assigning type %d to %s of type %d\n",
        ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_IDENTIFIER_NOT_STATEMENT] = {
        "'%s' is not a procedure call or assignment\n",
        ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_NON_BOOLEAN_EXPRESSION] = {
        "invalid expression type, which should be a boolean.\n",
        ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_VARIABLE_NOT_CALLABLE] = {
        "variable '%s' is not callable\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_PROCEDURE_IN_EXPRESSION] = {
        "procedure '%s' cannot be used in an expression\n",
        ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_INVALID_FACTOR] = {
        "invalid factor at line %d\n", ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_INCOMPATIBLE_OPERANDS] = {
        "incompatible types %d and %d for operator %c\n",
        ERROR_CATEGORY_SEMANTIC
    },
    [ERROR_TOKEN_MISMATCH_CHARACTER] = {
        "token %c mismatch at line %d\n", ERROR_CATEGORY_SYNTAX
    },
    [ERROR_TOKEN_MISMATCH_NUMBER] = {
        "token %d mismatch at line %d\n", ERROR_CATEGORY_SYNTAX
    },
    [ERROR_INVALID_ERROR_CODE] = {
        "internal error: invalid compiler error code %d\n",
        ERROR_CATEGORY_NONE
    }
};

void report_error(CompilerError error, ...)
{
    va_list arguments;

    if ((unsigned int)error >= COMPILER_ERROR_COUNT ||
        error_definitions[error].format == NULL) {
        fprintf(stderr, error_definitions[ERROR_INVALID_ERROR_CODE].format,
                (int)error);
        abort();
    }

    switch (error_definitions[error].category) {
        case ERROR_CATEGORY_SYNTAX:
            syn_errors++;
            break;
        case ERROR_CATEGORY_SEMANTIC:
            sem_errors++;
            break;
        case ERROR_CATEGORY_NONE:
            break;
    }

    va_start(arguments, error);
    vfprintf(stderr, error_definitions[error].format, arguments);
    va_end(arguments);
}
