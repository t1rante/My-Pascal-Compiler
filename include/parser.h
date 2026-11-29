#pragma once 
#include <stdio.h>
//extern T(void);
//extern R(void);
//extern Q(void);
//extern F(void);

enum _OBJTYPE_{
	NOTYPE = 0,
	VARIABLE,
	PROC_TYPE,
	FUNC_TYPE,
	PARAMETER
};

extern void match(int);
extern int gettoken(FILE *);
extern void idlist(void);
extern void stmlist(void);
extern void stmt(void);
extern void block(void);
extern void program(void);
extern int Expre(int);
extern int SmpExpre(int);
extern void arguments(void);
int isCompat(int, int);
int isAssignable(int, int);
extern void exprlist(void);
extern void parmlist(void);
extern int type(void);
extern int lookahead;

