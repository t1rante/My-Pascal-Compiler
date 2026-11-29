#include <keywords.h>
#include <string.h>

char *keyword[] = {
    "begin",
    "program",
    "var",
    "procedure",
    "function",
    "if",
    "then",
    "else",
    "while",
    "do",
    "repeat",
    "until",
    "not",
    "or",
    "and",
    "div",
    "mod",
    "true",
    "false",
    "integer",
    "long",
    "real",
    "double",
    "boolean",
    "end"
};

int iskeyword(char *lexeme){
    int i;
    for(i = BEGIN; i <= END; i++){
        if(strcmp(lexeme, keyword[i-BEGIN]) == 0){
            return i; //found token
        }
    }
    return 0; // not a keyword
}