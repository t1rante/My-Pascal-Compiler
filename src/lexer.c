#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <tokens.h>
#include <lexer.h>
#include <string.h>
#include <keywords.h>
#include <errors.h>

int linenumber = 1;

char lexeme[MAXSTRLEN+1];

void skipspaces(FILE *tape)
{
	int head;

	while((head = getc(tape)) != EOF && isspace((unsigned char)head)){
		if(head == '\n')
			linenumber++;
	}
	if(head != EOF)
		ungetc(head, tape);
} 

// check if it works: skipcomment
void skipscomment(FILE *tape)
{
	int head;

	for(;;){
		skipspaces(tape);
		head = getc(tape);
		if(head != '{'){
			if(head != EOF)
				ungetc(head, tape);
			return;
		}

		while((head = getc(tape)) != '}'){
			if(head == '\n')
				linenumber++;

			if(head == EOF){
				report_error(ERROR_UNTERMINATED_COMMENT);
				exit(-5); //error?! -4 ->
			}

			/*
			if(head == '{'){
				fprintf(stderr,"Error -4: { inside a comment");
				exit(-4); //error?! -4 -> 
			}
			*/

			if(head == '\\'){
				head = getc(tape);
				if(head == EOF){
					report_error(ERROR_UNTERMINATED_COMMENT);
					exit(-5);
				}
				if(head == '\n')
					linenumber++;
			}
		}
	}
}

int isASGN(FILE *tape)
{
	if ((lexeme[0] = getc(tape)) == ':') {
		if ( (lexeme[1] = getc(tape)) == '=' ) {
			lexeme[2] = 0;
			return ASGN;
		}
		ungetc(lexeme[1], tape);
	}
	ungetc(lexeme[0], tape);
	lexeme[0] = 0; // just for safety
	return 0;
}

int isRELOP(FILE *tape)
{
	lexeme[0] = getc(tape);
	switch (lexeme[0]){
		case '<':
			lexeme[1] = getc(tape);
			if(lexeme[1] == '='){
				lexeme[2] = 0;
				return LEQ;
			} 
			if(lexeme[1] == '>'){
				lexeme[2] = 0;
				return NEQ;
			}
			ungetc(lexeme[1], tape);
			lexeme[1] = 0;
			return '<';
			break;
		case '>':
			lexeme[1] = getc(tape);
			if(lexeme[1] == '='){
				lexeme[2] = 0;
				return GEQ;
			} 
			ungetc(lexeme[1], tape);
			lexeme[1] = 0;
			return '>';
			break;
		case '=':
			lexeme[1] = 0;
			return '=';
	}
	ungetc(lexeme[0], tape);
	lexeme[0] = 0;
	return 0;
}

// ID = [A-Za-z][A-Za-z0-9_]*

int isID(FILE *tape)
{
	int kwtoken;
	if (isalpha((lexeme[0] = getc(tape)))) {
		int i = 1;
		while(isalnum(lexeme[i] = getc(tape)) || lexeme[i] == '_'){
			if (i < MAXSTRLEN) {
				i++;
			}
		}
		ungetc(lexeme[i], tape);
		lexeme[i] = 0;
		kwtoken = iskeyword(lexeme); // this function also returns chosen keywords!
		if(kwtoken){
			return kwtoken;
		}

		return ID;
	}
	ungetc(lexeme[0], tape);
	return 0;
}

int isDEC(FILE *tape){ // simplified, just like Eraldo wanted
	int i;
	for(i = 0; isdigit(lexeme[i] = getc(tape)); i++);
	if(i){
		ungetc(lexeme[i],tape);
		lexeme[i] = 0;
		return DEC;
	}
	ungetc(lexeme[0], tape);
	lexeme[0] = 0;
	return 0;
}


// FLT = DEC EE | [0 - 9]* "." [0 - 9]+ EE? | [0 - 9]+ \. [0 - 9]* EE?
// ie: 3e8 3. .123 787.1293 123.574e-12

int isNUM(FILE *tape){
	int token = isDEC(tape); //is there integer part? it is added to lexeme already
	int i = 0;
	int head = getc(tape);
	int exponent_start; // was 'j' before
	char appendix[MAXSTRLEN+1];

	if(head == '.'){
		appendix[i++] = head;
		head = getc(tape);
		if(!token && !isdigit(head)){ //positive... (checks for at least one digit OR integer part)
			if(head != EOF){
				ungetc(head, tape);
			}
			ungetc('.', tape);
			return 0;
		}
		while(isdigit(head)){ // ... closure
			if(i < MAXSTRLEN) appendix[i++] = head;
			head = getc(tape);
		}
		token = FLT;
	}
	// expoent part begins
	if(token && (head == 'e' || head == 'E')){
		exponent_start = i; // sets start of expoent to current position
		if(i < MAXSTRLEN) {
			appendix[i++] = head; //if it doesnt lead to overflow, add to appendix
		}
		head = getc(tape);
		if(head == '+' || head == '-'){ // optional for '+'
			if(i < MAXSTRLEN) {
				appendix[i++] = head;
			}
			head = getc(tape);
		}
		if(!isdigit(head)){ // if E without digit, it is not a float DUE TO EXPONENTIAL (may stll be from .123)
			if(head != EOF) ungetc(head, tape);
			while(i > exponent_start) {
				ungetc(appendix[--i], tape);
			}
			appendix[i] = 0;
			if(token == FLT){ // last check for float: if it was [0-9]*.[0-9]+
				int available = MAXSTRLEN - strlen(lexeme); // checks to avoid overflow with concat
				if(i > available){
					i = available;
				} 
				appendix[i] = 0;
				strcat(lexeme, appendix);
			}
			return token;
		} do { //positive closure for E(+ | - | epsilon) (0-9)+    <- this last part
			if(i < MAXSTRLEN) appendix[i++] = head;
			head = getc(tape);
		} while(isdigit(head));
		token = FLT;
	}

	if(head != EOF){ // head wasn't '.' or 'E'/'e' OR last read NON DIGIT after positive closure
		ungetc(head, tape);
	}
	appendix[i] = 0;
	if(token == FLT){
		int available = MAXSTRLEN - strlen(lexeme);
		if(i > available) i = available; // another part for possible concat
		appendix[i] = 0;
		strcat(lexeme, appendix);
	}
	return token;
}

// Main module (not main function) to call everything above
// int gettoken(FILE *); // must be visible to the parser
            
int gettoken(FILE *src)
{
	int token;
	
	// find the next non white character
	skipscomment(src);

	if ( (token = isASGN(src)) ) return token;
	if ( (token = isRELOP(src)) ) return token;
	if ( (token = isID(src)) ) return token;
	if ( (token = isNUM(src)) ) return token; 
	// must be an ASCII character
	lexeme[1] = 0;
	token = getc(src); // even '\n' or ';'

	return token;
}
