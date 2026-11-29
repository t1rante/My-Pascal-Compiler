#pragma once

extern int iskeyword(char *lexeme);

enum KEYWORDS {
    BEGIN = 1001024,
    PROGRAM,
    VAR,
    PROCEDURE,
    FUNCTION,
    IF, //ifstmt head
    THEN,
    ELSE,
    WHILE, //whilestmt head
    DO,
    REPEAT, //repeatstmt head
    UNTIL,
    NOT,
    OR,
    AND,
    DIV,
    MOD,
    TRUE,
    FALSE,
    INTEGER, //32 bits integer
    LONG, // 64 bits integer
    REAL, // 32 bits floating
    DOUBLE, // 64 bits floating
    BOOLEAN,
    END
};