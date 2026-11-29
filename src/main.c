#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

#include "parser.h"
#include "errors.h"

/* Files used by the compiler */
FILE *source;
FILE *objfile;

int main(int argc, char *argv[])
{
    const char *output_name;
    char *temp_name;
    size_t temp_size;
    int temp_fd;
    int compilation_failed = 0;

    /* Checks the arguments */
    if (argc < 2) {
        report_error(ERROR_MISSING_SOURCE_FILE, -3);
        return -3;
    }

    if (argc > 3) {
        report_error(ERROR_TOO_MANY_COMMAND_LINE_ARGUMENTS);
        return -3;
    }

    /* Opens the source file */
    source = fopen(argv[1], "r");

    if (source == NULL) {
        report_error(ERROR_OPEN_SOURCE_FILE, argv[1], strerror(errno));
        return -1024;
    }

    /* Defines the output file name */
    output_name = (argc > 2) ? argv[2] : "a.out";

    /*
     * Creates a temporary file in the same directory as the output file.
     *
     * This allows rename() to be used later,
     * publishing the result only if the compilation
     * is successful.
     */
    temp_size = strlen(output_name) + sizeof(".tmp.XXXXXX");

    temp_name = malloc(temp_size);

    if (temp_name == NULL) {
        report_error(ERROR_MEMORY_ALLOCATION);
        fclose(source);
        return -5;
    }

    snprintf(temp_name, temp_size, "%s.tmp.XXXXXX", output_name);

    temp_fd = mkstemp(temp_name);

    if (temp_fd == -1) {
        report_error(ERROR_CREATE_TEMP_FILE, strerror(errno));

        free(temp_name);
        fclose(source);
        return -5;
    }

    objfile = fdopen(temp_fd, "w");

    if (objfile == NULL) {
        report_error(ERROR_OPEN_TEMP_FILE, strerror(errno));

        close(temp_fd);
        unlink(temp_name);

        free(temp_name);
        fclose(source);
        return -5;
    }

    /*
     * Initializes lexical and syntactic analysis.
     */
    lookahead = gettoken(source);

    program();

    /*
     * Checks whether the entire input has been consumed.
     * Otherwise, registers a syntax error.
     */
    if (lookahead != EOF) {
        report_error(ERROR_TRAILING_INPUT);
    }

    /*
     * Checks for read errors.
     */
    if (ferror(source)) {
        report_error(ERROR_READ_SOURCE_FILE);
        compilation_failed = 1;
    }

    /*
     * Checks for errors encountered during compilation.
     */
    if (syn_errors + sem_errors > 0) {
        report_error(ERROR_COMPILATION_SUMMARY,
                     syn_errors, sem_errors, syn_errors + sem_errors);

        compilation_failed = 1;
    }

    /*
     * Ensures that all data has been successfully
     * written to the temporary file.
     */
    if (fflush(objfile) != 0 || ferror(objfile)) {
        report_error(ERROR_WRITE_OUTPUT_FILE);

        compilation_failed = 1;
    }

    if (fclose(objfile) != 0) {
        report_error(ERROR_CLOSE_OUTPUT_FILE);

        compilation_failed = 1;
    }

    objfile = NULL;

    if (fclose(source) != 0) {
        report_error(ERROR_CLOSE_SOURCE_FILE);

        compilation_failed = 1;
    }

    source = NULL;

    /*
     * Publishes the result only if there are no errors.
     */
    if (!compilation_failed) {

        if (rename(temp_name, output_name) != 0) {
            report_error(ERROR_PUBLISH_OUTPUT_FILE, output_name, strerror(errno));

            unlink(temp_name);
            free(temp_name);

            return -5;
        }

        printf("Compilation completed successfully.\n");
        printf("Generated file: %s\n", output_name);

        free(temp_name);
        return 0;
    }

    /*
     * If an error occurs, discards the temporary file.
     * Any pre-existing output file remains untouched.
     */
    unlink(temp_name);

    free(temp_name);

    report_error(ERROR_COMPILATION_FAILED);

    return 1;
}