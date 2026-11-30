#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include "tokens.h"
#include "lexer.h"
#include "parser.h"
#include <stdbool.h>
#include "symtab.h"
#include "keywords.h"
#include "main.h"
#include "errors.h"
// TODO

//---------------------------------------------------------------------------------------------------


int lookahead; // anticipated read of a token to match the grammar token
int lexlvl = 0; // stands for pascal's next level for nested subprograms
static int root_scope_id = -1;
static int current_subprogram_descriptor = -1;

// we have multiple functions for "emit", all of them have the pourpose of generating assembly code

//  frame-relative accesses and static-link traversal
// remember, static link also happens when a procedure is declared inside another
static int emit_frame_pointer_for_scope(int target_scope_id, const char *reg)
{
    // current_scope_id tells us which routine's code is being generated
    int scope_id = current_scope_id;

    // check for for valid scope id
    if (scope_id < 0 || scope_id >= scope_count || target_scope_id < 0 || target_scope_id >= scope_count) {
        report_error(ERROR_INVALID_LEXICAL_SCOPE);
        return 0;
    }

    
    // Start with this routine's frame
    // If the symbol belongs to an outer routine, keep moving +16(%rbp) (climb scopes) until its frame is found
    fprintf(objfile, "\tmovq %%rbp, %%%s\n", reg);
    while (scope_id != target_scope_id) { // target_scope_id is a SCOPE id, not a symbol-table descriptor.
        scope_id = scopes[scope_id].parent_scope_id;
        if (scope_id < 0) {
            report_error(ERROR_NON_ANCESTOR_SCOPE);
            return 0;
        }
        fprintf(objfile, "\tmovq 16(%%%s), %%%s\n", reg, reg); 
    }
    return 1;
}

static int emit_symbol_address(int descriptor, const char *reg)
{
    int offset;

    // owner_scope_id says which routine frame contains this variable
    if (descriptor < 0 || descriptor >= symtab_nextentry || !emit_frame_pointer_for_scope(symtab[descriptor].owner_scope_id, reg))
        return 0;

    offset = symtab[descriptor].offset;
    if (symtab[descriptor].objtype == PARAMETER && symtab[descriptor].param_mode == PARAM_VAR) {
        fprintf(objfile, "\tmovq %d(%%%s), %%%s\n", offset, reg, reg); // A VAR parameter slot holds the address passed by its caller
    } else {
        fprintf(objfile, "\tleaq %d(%%%s), %%%s\n", offset, reg, reg); // A normal variable lives at its offset in the owning frame 
    } // lea calculates the effective address of a memory operand
    return 1;
}

static void emit_symbol_load(int descriptor, int type)
{
    int offset;

    if (descriptor < 0 || descriptor >= symtab_nextentry || !emit_frame_pointer_for_scope(symtab[descriptor].owner_scope_id, "r11"))
        return;

    offset = symtab[descriptor].offset;
    if (symtab[descriptor].objtype == PARAMETER && symtab[descriptor].param_mode == PARAM_VAR) {
        fprintf(objfile, "\tmovq %d(%%r11), %%r11\n", offset); // A VAR parameter slot holds the address passed by its caller (again)
        offset = 0;
    } // using %r11 for these manipulation

    switch (type) {
        case INT32: fprintf(objfile, "\tmovl %d(%%r11), %%eax\n", offset); break;
        case INT64: fprintf(objfile, "\tmovq %d(%%r11), %%rax\n", offset); break;
        case FLT32: fprintf(objfile, "\tmovss %d(%%r11), %%xmm0\n", offset); break;
        case FLT64: fprintf(objfile, "\tmovsd %d(%%r11), %%xmm0\n", offset); break;
    }
}

// assembly to store symbol
static void emit_symbol_store(int descriptor, int type)
{
    int offset; 

    if (descriptor < 0 || descriptor >= symtab_nextentry || !emit_frame_pointer_for_scope(symtab[descriptor].owner_scope_id, "r11"))
        return; // check availability

    offset = symtab[descriptor].offset;
    if (symtab[descriptor].objtype == PARAMETER && symtab[descriptor].param_mode == PARAM_VAR) {
        fprintf(objfile, "\tmovq %d(%%r11), %%r11\n", offset);
        offset = 0;
    }

    switch (type) { // choose which mov type to use, as well as which register
        case INT32: fprintf(objfile, "\tmovl %%eax, %d(%%r11)\n", offset); break;
        case INT64: fprintf(objfile, "\tmovq %%rax, %d(%%r11)\n", offset); break;
        case FLT32: fprintf(objfile, "\tmovss %%xmm0, %d(%%r11)\n", offset); break;
        case FLT64: fprintf(objfile, "\tmovsd %%xmm0, %d(%%r11)\n", offset); break;
    }
}

void program(void){
    fprintf(objfile, ".text\n");
    match(PROGRAM);
    match(ID);
    root_scope_id = symtab_scope_create(-1, -1); // The main program is the root of the lexical-scope tree. 
    if (root_scope_id < 0) {
        report_error(ERROR_SCOPE_TABLE_OVERFLOW); // this probably should never happen
        return;
    }
    current_scope_id = root_scope_id;
    /*[[1]] Track nesting depth for declarations and diagnostics. */
    lexlvl++; 
    /*[[1]]*/
    match('(');
    idlist();
    match(')');
    match(';');
    block();
    match('.');
    /*[[2]] Main has finished: discard its symbols and leave its level. */
    symtab_release();
    lexlvl--; 
    /*[[2]]*/
}

void idlist(void)
{
_id_header:

    if (symtab_lookup_current(lexeme) >= 0) {
        report_error(ERROR_REDECLARATION, lexeme, linenumber);
    } else {
        /*[[1]] save ID, even though you don't know type, also check for overflow*/
        if (symtab_append(lexeme) < 0) {
            report_error(ERROR_SYMBOL_TABLE_OVERFLOW);
        }
        /*[[1]]*/
    }

    match(ID);

    if (lookahead == ',') {
        match(',');
        goto _id_header;
    }
}

int symtab_declare_subprogram(const char *name, int objtype)
{
    int descriptor;

    // Verify if current name has already been used
    if (symtab_lookup_current(name) >= 0) {
        report_error(ERROR_SUBPROGRAM_REDECLARATION, name, linenumber);
        return -1;
    }

    // If it got here, then it is safe to insert in symtab
    descriptor = symtab_append(name);

    if (descriptor < 0) {
        report_error(ERROR_SYMBOL_TABLE_OVERFLOW);
        return -1;
    }

    // define this as a subprogram
    symtab[descriptor].objtype = objtype; // objtype is expected to be subprogram
    symtab[descriptor].type = VOID; // procedure initially with no return

    return descriptor;
}

/*
// Parse one block (declarations plus BEGIN/END body) and emit its routine
// Each block is associated with a SCOPE, which describes one activation record
 * Scope records stay available for code generation even after the temporary symbol-table entries for a finished nested routine are released
 
 */
void block(void) // Parse one block (declarations plus BEGIN/END body) and emit its routine
{   
    // Locals and parameters belong to this block's activation record.
    int i1, i2; // lower and upper limit for batch update
    int batch_type; // type for batch update in symtab
    int scope_id = current_scope_id; // scope id for this block
    int routine_descriptor; //routine index in symtab

    if (scope_id < 0 || scope_id >= scope_count) {
        report_error(ERROR_BLOCK_WITHOUT_SCOPE);
        return;
    }

    /* The descriptor is the symbol for this routine; main has no descriptor. */
    routine_descriptor = scopes[scope_id].routine_descriptor; 
    if (routine_descriptor < 0) { // -1 is for main
        fprintf(objfile, "\t.globl main\nmain:\n");
        fprintf(objfile, "\tjmp .Lbody_%d\n", scope_id);
    }

    if(lookahead == VAR){
        match(VAR);
    _block_header: // Read each declaration batch and assign its frame offsets.
        /*[[1]]*/
        i1 = symtab_nextentry; 
        idlist();
        /*[[1]]*/
        /*[[2]]*/
        match(':');
        i2 = symtab_nextentry;
        batch_type = type();
        symtab_update_symbols_type(i1, i2, batch_type, VARIABLE); //batch update
        for (int i = i1; i < i2; i++) {
            if (symtab_allocate_local(i) < 0) {
                report_error(ERROR_LOCAL_ALLOCATION, symtab[i].name);
            }
        }
        /*[[2]]*/
        match(';');
        if(lookahead == ID)
            goto _block_header;
    }



    // This puts each routine's descriptor in the enclosing scope, so calls can find it.
    while(lookahead == PROCEDURE || lookahead == FUNCTION){
        char sbpname[MAXSTRLEN+1];
        int f_type = 0;
        int objtype;
        int func_flag = lookahead == FUNCTION;
        int descriptor;
        int child_scope_id;
        /* Save the enclosing scope so it can be restored after this body. */
        int parent_scope_id = current_scope_id;
        int previous_descriptor = current_subprogram_descriptor;

        match(lookahead);
        strcpy(sbpname, lexeme);
        match(ID);
        objtype = func_flag ? FUNC_TYPE : PROC_TYPE;
        descriptor = symtab_declare_subprogram(sbpname, objtype); // Declare nested routines before parsing their bodies 
        // This puts each routine's descriptor in the enclosing scope, so calls can find it.
        // The descriptor is a symbol-table index, the new body gets its own SCOPE id, whose parent is the enclosing routine SCOPE id
         
        child_scope_id = symtab_scope_create(parent_scope_id, descriptor); // create scope for this procedure/function
        if (child_scope_id < 0) {
            report_error(ERROR_SCOPE_TABLE_OVERFLOW);
            child_scope_id = parent_scope_id;
        }
        if (descriptor >= 0) {
            symtab[descriptor].signature_id = descriptor; // signature_id selects this routine saved parameter types/modes
            symtab[descriptor].body_scope_id = child_scope_id; // body_scope_id selects its body/frame and assembly label
            symtab[descriptor].parent_scope_id = parent_scope_id; // parent_scope_id identifies the frame passed as its static link
            // The signature is indexed by descriptor and starts with no params
            signatures[descriptor].count = 0;
        }
        // Parse declarations in the new scope 
        // Newly declared parameters and locals now get this child_scope_id as their owner_scope_id
        current_scope_id = child_scope_id;
        lexlvl++;

        current_subprogram_descriptor = descriptor; // obtain descriptor for current subprogram
        parmlist();
        if(func_flag) {
            match(':');
            f_type = type();
            if(descriptor >= 0)
                symtab[descriptor].type = f_type;
            // A function result is stored in a hidden slot in its own frame
            symtab_reserve_return_slot(child_scope_id);
        }

        match(';');
        // The routine body is emitted here, but must not run while execution falls through declarations
        // Calls jump directly to its .Lsub label.
        fprintf(objfile, "\tjmp .Lafter_%d\n.Lsub_%d:\n\tjmp .Lbody_%d\n", child_scope_id, child_scope_id, child_scope_id);
        block();
        // Its scope metadata remains for generated code
        // Only its symbols are removed from the active symbol table before parsing sibling routines
        symtab_release();
        current_scope_id = parent_scope_id;
        lexlvl--;
        current_subprogram_descriptor = previous_descriptor;
        match(';');
        fprintf(objfile, ".Lafter_%d:\n", child_scope_id);
    }

    // All locals and any function-result slot are now known, so the frame can be sized before emitting its prologue
    // Nested routines have separate frames
    symtab_finalize_scope(scope_id); // Each block is associated with a SCOPE, which describes one activation record
    //Scope records stay available for code generation even after the temporary symbol-table entries for a finished nested routine are released
    fprintf(objfile, ".Lbody_%d:\n\tpushq %%rbp\n\tmovq %%rsp, %%rbp\n", scope_id);
    if (scopes[scope_id].frame_size > 0)
        fprintf(objfile, "\tsubq $%d, %%rsp\n", scopes[scope_id].frame_size);

    match(BEGIN); // start the executable statements of this block
    stmlist();
    match(END);

    if (routine_descriptor >= 0 &&
        symtab[routine_descriptor].objtype == FUNC_TYPE) {
        int return_offset = scopes[scope_id].return_offset;
        int return_type = symtab[routine_descriptor].type;
        if (return_type == INT32) // correct registrator manipulation for each type
            fprintf(objfile, "\tmovl %d(%%rbp), %%eax\n", return_offset);
        else if (return_type == INT64)
            fprintf(objfile, "\tmovq %d(%%rbp), %%rax\n", return_offset);
        else if (return_type == FLT32)
            fprintf(objfile, "\tmovss %d(%%rbp), %%xmm0\n", return_offset);
        else if (return_type == FLT64)
            fprintf(objfile, "\tmovsd %d(%%rbp), %%xmm0\n", return_offset);
    }

    fprintf(objfile, "\tleave\n\tret\n");
}


int type(void)
{
    int typetoken;
    switch(lookahead){
        case INTEGER: // 32-bit signed integer type
            typetoken = INT32;
            match(INTEGER);
            break;
        case LONG: // 64-bit signed integer type
            typetoken = INT64;
            match(LONG);
            break;
        case REAL: // 32-bit floating-point type
            typetoken = FLT32;
            match(REAL);
            break;
        case DOUBLE: // 64-bit floating-point type
            typetoken = FLT64;
            match(DOUBLE);
            break;
        case BOOLEAN: // New Boolean type
            typetoken = BOOL;
            match(BOOLEAN);
            break;
        default:
            return 0;
    }
    return typetoken;
}

void parmlist(void)
{
    //(var a, b, c: int; VAR d, f, g: char;)
    /*[[1]]*/
    int batch_type, i1, i2;
    int param_mode;
    /*[[1]]*/
    if(lookahead == '('){
        match('(');
    _parmlist_header:
        param_mode = PARAM_VALUE;
        if(lookahead == VAR){
            match(VAR);
            param_mode = PARAM_VAR;
        }
        /*[[1]]*/
        i1 = symtab_nextentry;
        idlist(); 
        /*[[1]]*/
        /*[[2]]*/
        i2 = symtab_nextentry;
        /*[[2]]*/
        match(':');
        /*[[2]]*/
        batch_type = type();
        // Parse formal parameters, the parameter symbols are needed while parsing the routine body
        symtab_update_symbols_type(i1, i2, batch_type, PARAMETER);
        for(int i = i1; i < i2; i++) {
            symtab[i].param_mode = param_mode;
            // Reserve this parameter's incoming slot in the current SCOPE
            if (symtab_allocate_parameter(i) < 0) {
                report_error(ERROR_PARAMETER_ALLOCATION, symtab[i].name);
            }

            if (current_subprogram_descriptor >= 0) {
                // Calls use this list to check argument count, type and VAR mode.
                // SIGNATURE/PARAMINFO is the persistent copy used later to check calls, even after those symbols are removed from the active symbol table
                SIGNATURE *signature =&signatures[symtab[current_subprogram_descriptor].signature_id];
                if (signature->count >= MAXPARAMS) {
                    report_error(ERROR_TOO_MANY_PARAMETERS, symtab[current_subprogram_descriptor].name);
                } else {
                    // Save one PARAMINFO per declared name, in source order
                    signature->params[signature->count].type = batch_type;
                    signature->params[signature->count].mode = param_mode;
                    signature->count++;
                }
            }
        }
        /*[[2]]*/
        if(lookahead == ';'){
            match(';');
            goto _parmlist_header; // allows for multiples fars to be declared in parameter list
        } // parmlist_header is in the right place, and allows for:
        // Var a: int; Var b: char; AND Var a: int; b: char; AND a: int; b: char
        match(')'); // no HEADING (function as parameters)
    }
}

void stmlist(void) 
{
    _stmt_header:
        stmt();
        if(lookahead == ';'){
            match(';');
            goto _stmt_header;
        }
}




int nextlabel = 1;
static int next_float_label = 1;

static void emit_condition_jump(const char *instruction, int label) 
{
    fprintf(objfile, "\ttestl %%eax, %%eax\n\t%s .L%d\n", instruction, label);
}

// internal stack calling convention for procedures and functions, the magic for subprograms
static void emit_subprogram_call(int descriptor)
{
    SIGNATURE *signature;
    int expected; 
    int actual = 0; // compared with expected
    int argument_area;
    int has_parentheses = lookahead == '(';

    if (descriptor < 0 || descriptor >= symtab_nextentry || //descriptor identifies the routine's symbol-table entry
        symtab[descriptor].body_scope_id < 0) { //body_scope_id selects the code label
        report_error(ERROR_INVALID_SUBPROGRAM_CALL);
        if (has_parentheses)
            arguments();
        return;
    }

    signature = &signatures[symtab[descriptor].signature_id];
    expected = signature->count; //signature contains the expected arguments
    
    // One 8-byte slot for the static link plus one slot per formal parameter
    argument_area = ((expected + 1) * 8 + 15) & ~15;
    fprintf(objfile, "\tsubq $%d, %%rsp\n", argument_area);

    if (has_parentheses) {
        match('(');
        while (lookahead != ')' && lookahead != EOF) {
            if (actual < expected) {
                
                PARAMINFO formal = signature->params[actual]; //PARAMINFO describes the formal parameter at this position
                int slot_offset = 8 + actual * 8;

                if (formal.mode == PARAM_VAR) {
                    // VAR arguments pass an address, so the actual must be a variable
                    if (lookahead != ID) {
                        report_error(ERROR_VAR_ARGUMENT_NEEDS_VARIABLE, actual + 1, symtab[descriptor].name);
                        if (lookahead != ')' && lookahead != ',')
                            Expre(VOID);
                        fprintf(objfile, "\tmovq $0, %d(%%rsp)\n", slot_offset);
                    } else {
                        char argument_name[MAXSTRLEN + 1];
                        int argument_descriptor;

                        strcpy(argument_name, lexeme);
                        match(ID);
                        argument_descriptor = symtab_lookup(argument_name);
                        if (argument_descriptor < 0 || (symtab[argument_descriptor].objtype != VARIABLE && symtab[argument_descriptor].objtype != PARAMETER)) {
                            report_error(ERROR_VAR_ARGUMENT_NOT_VARIABLE, argument_name);
                            fprintf(objfile, "\tmovq $0, %d(%%rsp)\n", slot_offset);
                        } else {
                            if (symtab[argument_descriptor].type != formal.type) {
                                report_error(ERROR_VAR_ARGUMENT_TYPE_MISMATCH,
                                             argument_name,
                                             symtab[descriptor].name);
                            }
                            if (emit_symbol_address(argument_descriptor, "r11"))
                                fprintf(objfile, "\tmovq %%r11, %d(%%rsp)\n",
                                        slot_offset);
                            else
                                fprintf(objfile, "\tmovq $0, %d(%%rsp)\n", slot_offset);
                        }
                    }
                } else {
                    
                    int actual_type = Expre(formal.type); //value arguments are evaluated and converted to the formal type
                    if (!isAssignable(formal.type, actual_type)) {
                        report_error(ERROR_ARGUMENT_TYPE_MISMATCH,
                                     actual + 1, symtab[descriptor].name);
                        fprintf(objfile, "\tmovq $0, %d(%%rsp)\n", slot_offset);
                    } else { // treatment for each type
                        switch (formal.type) {
                            case INT32:
                                fprintf(objfile, "\tmovl %%eax, %d(%%rsp)\n", slot_offset);
                                break;
                            case INT64:
                                if (actual_type == INT32)
                                    fprintf(objfile, "\tmovslq %%eax, %%rax\n");
                                fprintf(objfile, "\tmovq %%rax, %d(%%rsp)\n", slot_offset);
                                break;
                            case FLT32:
                                if (actual_type == INT32)
                                    fprintf(objfile, "\tcvtsi2ssl %%eax, %%xmm0\n");
                                else if (actual_type == INT64)
                                    fprintf(objfile, "\tcvtsi2ssq %%rax, %%xmm0\n");
                                else if (actual_type == FLT64)
                                    fprintf(objfile, "\tcvtsd2ss %%xmm0, %%xmm0\n");
                                fprintf(objfile, "\tmovss %%xmm0, %d(%%rsp)\n", slot_offset);
                                break;
                            case FLT64:
                                if (actual_type == INT32)
                                    fprintf(objfile, "\tcvtsi2sdl %%eax, %%xmm0\n");
                                else if (actual_type == INT64)
                                    fprintf(objfile, "\tcvtsi2sdq %%rax, %%xmm0\n");
                                else if (actual_type == FLT32)
                                    fprintf(objfile, "\tcvtss2sd %%xmm0, %%xmm0\n");
                                fprintf(objfile, "\tmovsd %%xmm0, %d(%%rsp)\n", slot_offset);
                                break;
                            default:
                                report_error(ERROR_UNSUPPORTED_PARAMETER_TYPE,
                                             symtab[descriptor].name);
                                fprintf(objfile, "\tmovq $0, %d(%%rsp)\n", slot_offset);
                                break;
                        }
                    }
                }
            } else {
                report_error(ERROR_TOO_MANY_ARGUMENTS,
                             symtab[descriptor].name);
                Expre(VOID);
            }

            actual++;
            if (lookahead != ',')
                break;
            match(',');
        }
        match(')');
    }

    if (actual < expected) {
        report_error(ERROR_TOO_FEW_ARGUMENTS, symtab[descriptor].name);
        for (int i = actual; i < expected; i++)
            fprintf(objfile, "\tmovq $0, %d(%%rsp)\n", 8 + i * 8);
    }

    
    if (emit_frame_pointer_for_scope(symtab[descriptor].parent_scope_id, "r11")) //The static link points to the frame of the scope where this routine was declared. This is what lets nested code access variables from outer routines
        fprintf(objfile, "\tmovq %%r11, 0(%%rsp)\n");
    else
        fprintf(objfile, "\tmovq $0, 0(%%rsp)\n");

    
    fprintf(objfile, "\tcall .Lsub_%d\n", symtab[descriptor].body_scope_id); //body scope id is also the number used to name this routine's entry label.
    fprintf(objfile, "\taddq $%d, %%rsp\n", argument_area);
}

void stmt(void)
{
    int lbl1;
    int lbl2;
    int synthesized_type, prior_type = 0;
    char varname[MAXSTRLEN+1];
    int symtab_descriptor;
    switch(lookahead){
        case ID:
            // An identifier may name storage, a function result, or a subprogram
            strcpy(varname, lexeme);
            symtab_descriptor = symtab_lookup(varname);
            if (symtab_descriptor < 0) {
                report_error(ERROR_UNDEFINED_IDENTIFIER, varname, lexlvl);
                match(ID);
                if (lookahead == ASGN) {
                    match(ASGN);
                    Expre(0);
                } else if (lookahead == '(') {
                    arguments();
                }
                break;
            }

            prior_type = symtab[symtab_descriptor].type;
            match(ID);

            if (lookahead == ASGN) {
                // Function-name assignment writes the hidden return slot in its own frame
                int is_function_result =
                    symtab[symtab_descriptor].objtype == FUNC_TYPE &&
                    symtab[symtab_descriptor].body_scope_id == current_scope_id;

                match(ASGN);
                synthesized_type = Expre(prior_type);

                if (symtab[symtab_descriptor].objtype != VARIABLE &&
                    symtab[symtab_descriptor].objtype != PARAMETER &&
                    !is_function_result) {
                    report_error(ERROR_NOT_ASSIGNABLE, varname);
                } else if (synthesized_type == 0) {
                    report_error(ERROR_INVALID_ASSIGNMENT_EXPRESSION, varname);
                } else if (!isAssignable(prior_type, synthesized_type)) {
                    report_error(ERROR_ASSIGNMENT_TYPE_MISMATCH,
                                 synthesized_type, varname, prior_type);
                } else {
                    if (prior_type == FLT32) {
                        if (synthesized_type == INT32)
                            fprintf(objfile, "\tcvtsi2ssl %%eax, %%xmm0\n");
                        else if (synthesized_type == INT64)
                            fprintf(objfile, "\tcvtsi2ssq %%rax, %%xmm0\n");
                        else if (synthesized_type == FLT64)
                            fprintf(objfile, "\tcvtsd2ss %%xmm0, %%xmm0\n");
                    } else if (prior_type == FLT64) {
                        if (synthesized_type == INT32)
                            fprintf(objfile, "\tcvtsi2sdl %%eax, %%xmm0\n");
                        else if (synthesized_type == INT64)
                            fprintf(objfile, "\tcvtsi2sdq %%rax, %%xmm0\n");
                        else if (synthesized_type == FLT32)
                            fprintf(objfile, "\tcvtss2sd %%xmm0, %%xmm0\n");
                    }

                    if (is_function_result) {
                        int return_offset =
                            scopes[current_scope_id].return_offset;
                        if (prior_type == INT32)
                            fprintf(objfile, "\tmovl %%eax, %d(%%rbp)\n", return_offset);
                        else if (prior_type == INT64)
                            fprintf(objfile, "\tmovq %%rax, %d(%%rbp)\n", return_offset);
                        else if (prior_type == FLT32)
                            fprintf(objfile, "\tmovss %%xmm0, %d(%%rbp)\n", return_offset);
                        else if (prior_type == FLT64)
                            fprintf(objfile, "\tmovsd %%xmm0, %d(%%rbp)\n", return_offset);
                    } else {
                        // Local, outer-scope, and VAR-parameter stores share the frame helper
                        emit_symbol_store(symtab_descriptor, prior_type);
                    }
                }
            } else if (symtab[symtab_descriptor].objtype == PROC_TYPE ||
                       symtab[symtab_descriptor].objtype == FUNC_TYPE) {
                emit_subprogram_call(symtab_descriptor);
            } else {
                report_error(ERROR_IDENTIFIER_NOT_STATEMENT, varname);
                if (lookahead == '(')
                    arguments();
            }
            break;
        case BEGIN:
            match(BEGIN);
            stmlist();
            match(END);
            break;
            
        case IF:
            match(IF);
            synthesized_type = Expre(VOID);
            if(synthesized_type != BOOL){
                report_error(ERROR_NON_BOOLEAN_EXPRESSION);
            }
            lbl1 = nextlabel++;
            emit_condition_jump("jz", lbl1);
            match(THEN);
            stmt();
            if(lookahead == ELSE){
                match(ELSE);
                lbl2 = nextlabel++;
                fprintf(objfile, "\tjmp .L%d\n.L%d:\n", lbl2, lbl1);
                stmt();
                fprintf(objfile, ".L%d:\n", lbl2);
            } else {
                fprintf(objfile, ".L%d:\n", lbl1);
            }
            break;

        case REPEAT:
            match(REPEAT);
            lbl1 = nextlabel++;
            fprintf(objfile, ".L%d:\n", lbl1);
            stmlist();
            match(UNTIL);
            synthesized_type = Expre(VOID);
            if(synthesized_type != BOOL){
                report_error(ERROR_NON_BOOLEAN_EXPRESSION);
            }
            emit_condition_jump("jz", lbl1);
            break;

        case WHILE:
            match(WHILE);
            lbl1 = nextlabel++;
            lbl2 = nextlabel++;
            fprintf(objfile, ".L%d:\n", lbl1);
            synthesized_type = Expre(VOID);
            if(synthesized_type != BOOL){
                report_error(ERROR_NON_BOOLEAN_EXPRESSION);
            }
            emit_condition_jump("jz", lbl2);
            match(DO);
            stmt();
            fprintf(objfile, "\tjmp .L%d\n.L%d:\n", lbl1, lbl2);
            break;
        default: // no WITH, CASE, FOR
            ; //empty statement
    }
} 

void arguments(void){
    if(lookahead == '('){
        match('(');
        exprlist();
        match(')');
    } else {
        ; //mimick epsilon
    }
}

void exprlist(void){
_expr_header:
    Expre(VOID);
    if(lookahead == ','){
        match(',');
        goto _expr_header;
    }
}


static int factor(int inherited);
static int term(int inherited);

static int factor(int inherited)
{
    int synthesized_type = 0;
    char name[MAXSTRLEN+1];

   
    if(lookahead == '+' || lookahead == '-'){ //Handle unary signs as factors
        int sign = lookahead;
        match(lookahead);
        synthesized_type = factor(inherited); //recursive call to factor() to see until the end
        if(sign == '-'){ // negate the value in the appropriate register
            if(synthesized_type == INT32)
                fprintf(objfile, "\tnegl %%eax\n");
            else if(synthesized_type == INT64)
                fprintf(objfile, "\tnegq %%rax\n");
            else if(synthesized_type == FLT32)
                fprintf(objfile, "\txorps %%xmm1, %%xmm1\n\tsubss %%xmm0, %%xmm1\n\tmovaps %%xmm1, %%xmm0\n");
            else if(synthesized_type == FLT64)
                fprintf(objfile, "\txorpd %%xmm1, %%xmm1\n\tsubsd %%xmm0, %%xmm1\n\tmovapd %%xmm1, %%xmm0\n");
        }
        return synthesized_type; // return the type of the factor after handling unary signs
    }
//if it reaches here, it means that the factor is not a unary sign, so we proceed to handle other cases
    switch(lookahead){
        case ID:
            strcpy(name, lexeme);
            {
                int descriptor = symtab_lookup(name);
                if(descriptor < 0){
                    report_error(ERROR_UNDEFINED_IDENTIFIER, name, lexlvl);
                    synthesized_type = 0;
                    match(ID);
                } else {
                    match(ID);
                    if (symtab[descriptor].objtype == FUNC_TYPE) {
                        emit_subprogram_call(descriptor);
                        synthesized_type = symtab[descriptor].type;
                    } else if (symtab[descriptor].objtype == VARIABLE ||
                               symtab[descriptor].objtype == PARAMETER) {
                        if (lookahead == '(') {
                            report_error(ERROR_VARIABLE_NOT_CALLABLE, name);
                            arguments();
                            synthesized_type = 0;
                        } else {
                            // Load variables through their owning frame or through a VAR reference
                            synthesized_type = symtab[descriptor].type;
                            emit_symbol_load(descriptor, synthesized_type);
                        }
                    } else {
                        report_error(ERROR_PROCEDURE_IN_EXPRESSION, name);
                        if (lookahead == '(')
                            arguments();
                        synthesized_type = 0;
                    }
                }
            }
            break;
        case DEC:
        case UINT:
            synthesized_type = INT32; // 32-bit signed integer type, is the same as DEC because DEC is a subset of UINT, and UINT is a subset of INT32
            fprintf(objfile, "\tmovl $%s, %%eax\n", lexeme);
            match(lookahead);
            break;
        case TRUE:
        case FALSE:
            synthesized_type = BOOL;
            fprintf(objfile, "\tmovl $%d, %%eax\n",
                    lookahead == TRUE ? 1 : 0);
            match(lookahead);
            break;
        case FLT:
            synthesized_type = FLT32;
            {
                int label = next_float_label++;
                fprintf(objfile, "\n.section .rodata\n.LFLT%d:\n\t.float %s\n.text\n", // usign relative adressing to load the float literal into the xmm0 register
                    label, lexeme); // note that we area delagating the process of bit reiterpretation to the assembler, which will handle the conversion of the float literal into its binary representation
                fprintf(objfile, "\tmovss .LFLT%d(%%rip), %%xmm0\n", label);
            } 
            match(FLT);
            break;
        // Now we handle the case of parentheses, which indicates a subexpression
        case '(':
            match('('); 
            synthesized_type = Expre(inherited); // evaluate the expression inside the parentheses
            match(')');
            break;
        default:
        // If none of the above cases match, it means we have an invalid factor
            report_error(ERROR_INVALID_FACTOR, linenumber);
    }
    
    return synthesized_type; // Return the synthesized type of the factor, which will be used in higher-level expressions
}

static void emit_float_arithmetic(int left_type, int right_type, int result_type, int oper, int saved_bytes)
{

	//this function emits the assembly code for floating-point arithmetic operations, 
	//handling type conversions and the appropriate SSE instructions based on the operand types and the operation specified
    const char *suffix = result_type == FLT32 ? "ss" : "sd";

    if(result_type == FLT32){ //case for 32-bit floating-point result
        if(right_type == INT32) // convert integer to float
            fprintf(objfile, "\tcvtsi2ssl %%eax, %%xmm0\n");
        else if(right_type == INT64)
            fprintf(objfile, "\tcvtsi2ssq %%rax, %%xmm0\n");
        else if(right_type == FLT64)
            fprintf(objfile, "\tcvtsd2ss %%xmm0, %%xmm0\n");
    } else {
        if(right_type == INT32) // convert integer to double
            fprintf(objfile, "\tcvtsi2sdl %%eax, %%xmm0\n");
        else if(right_type == INT64) // convert long integer to double
            fprintf(objfile, "\tcvtsi2sdq %%rax, %%xmm0\n");
        else if(right_type == FLT32) // convert float to double
            fprintf(objfile, "\tcvtss2sd %%xmm0, %%xmm0\n");
    }

    if(left_type == INT32){ // convert integer to float/double
        fprintf(objfile, "\tmovl 0(%%rsp), %%ecx\n");
        fprintf(objfile, result_type == FLT32
            ? "\tcvtsi2ssl %%ecx, %%xmm1\n"
            : "\tcvtsi2sdl %%ecx, %%xmm1\n");
    } else if(left_type == INT64){ // convert long integer to float/double
        fprintf(objfile, "\tmovq 0(%%rsp), %%rcx\n");
        fprintf(objfile, result_type == FLT32
            ? "\tcvtsi2ssq %%rcx, %%xmm1\n"
            : "\tcvtsi2sdq %%rcx, %%xmm1\n");
    } else if(left_type == FLT32){ // convert float to double if needed
        fprintf(objfile, "\tmovss 0(%%rsp), %%xmm1\n");
        if(result_type == FLT64)
            fprintf(objfile, "\tcvtss2sd %%xmm1, %%xmm1\n");
    } else { // left_type == FLT64
        fprintf(objfile, "\tmovsd 0(%%rsp), %%xmm1\n");
        if(result_type == FLT32) // convert double to float if needed
            fprintf(objfile, "\tcvtsd2ss %%xmm1, %%xmm1\n");
    }
// Perform the arithmetic operation based on the operator
    if(oper == '+')
        fprintf(objfile, "\tadd%s %%xmm0, %%xmm1\n", suffix);
    else if(oper == '-')
        fprintf(objfile, "\tsub%s %%xmm0, %%xmm1\n", suffix);
    else if(oper == '*')
        fprintf(objfile, "\tmul%s %%xmm0, %%xmm1\n", suffix);
    else
        fprintf(objfile, "\tdiv%s %%xmm0, %%xmm1\n", suffix);

    fprintf(objfile, "\tmov%s %%xmm1, %%xmm0\n\taddq $%d, %%rsp\n",
        suffix, saved_bytes);
}

static int term(int inherited)
{
    int left_type = factor(inherited);
    // Process multiplication and division before addition and subtraction.
    while(lookahead == '*' || lookahead == '/' ||
          lookahead == DIV || lookahead == MOD){
        int oper = lookahead;
        int original_left_type = left_type;
        int left_saved = 0;
        
        // Save the left operand on the stack based on its type        
        if(left_type == INT32 || left_type == INT64){
            fprintf(objfile, "\tpushq %%rax\n");
            left_saved = 8;
        } else if(left_type == FLT32){
            fprintf(objfile, "\tsubq $16, %%rsp\n");
            fprintf(objfile, "\tmovss %%xmm0, 0(%%rsp)\n");
            left_saved = 16;
        } else if(left_type == FLT64){
            fprintf(objfile, "\tsubq $16, %%rsp\n");
            fprintf(objfile, "\tmovsd %%xmm0, 0(%%rsp)\n");
            left_saved = 16;
        }
        
        // Match the operator and evaluate the right operand
        match(oper);
        int right_type = factor(inherited);
        int compatible_type = isCompat(left_type, right_type);

        // Handle division cases where integer division results in a floating-point type
        if(oper == '/' && compatible_type == INT32)
            compatible_type = FLT32;
        else if(oper == '/' && compatible_type == INT64)
            compatible_type = FLT64;
        
        // Handle cases where the types are incompatible for the operation
        if(!compatible_type){
            report_error(ERROR_INCOMPATIBLE_OPERANDS,
                         left_type, right_type,
                         oper == DIV || oper == MOD ? '%' : oper);
            if(left_saved)
                fprintf(objfile, "\taddq $%d, %%rsp\n", left_saved);
            left_type = 0;
            continue;
        }
        
        // If the types are compatible, update left_type to the compatible type
        left_type = compatible_type;
        if(left_type == FLT32 || left_type == FLT64){
            emit_float_arithmetic(original_left_type, right_type, left_type,
                                  oper, left_saved);
            continue;
        }
        // Handle integer multiplication and division
        if(left_type == INT32){
            if(oper == DIV || oper == MOD){
                fprintf(objfile, "\tmovl %%eax, %%ecx\n");
                fprintf(objfile, "\tpopq %%rax\n");
                fprintf(objfile, "\tcdq\n");
                fprintf(objfile, "\tidivl %%ecx\n");
                if(oper == MOD)
                    fprintf(objfile, "\tmovl %%edx, %%eax\n");
            } else {
            fprintf(objfile, "\tmovl %%eax, %%ecx\n");
            fprintf(objfile, "\tpopq %%rax\n");
            fprintf(objfile, "\timull %%ecx, %%eax\n");
            }
        } else if(left_type == INT64){
            if(oper == DIV || oper == MOD){
                if(right_type == INT32)
                    fprintf(objfile, "\tmovslq %%eax, %%rax\n");
                fprintf(objfile, "\tpopq %%rcx\n");
                if(original_left_type == INT32)
                    fprintf(objfile, "\tmovslq %%ecx, %%rcx\n");
                fprintf(objfile, "\tmovq %%rax, %%rbx\n");
                fprintf(objfile, "\tmovq %%rcx, %%rax\n");
                fprintf(objfile, "\tcqo\n");
                fprintf(objfile, "\tidivq %%rbx\n");
                if(oper == MOD)
                    fprintf(objfile, "\tmovq %%rdx, %%rax\n");
            } else {
                if(right_type == INT32)
                    fprintf(objfile, "\tmovslq %%eax, %%rax\n");
                fprintf(objfile, "\tpopq %%rcx\n");
                if(original_left_type == INT32)
                    fprintf(objfile, "\tmovslq %%ecx, %%rcx\n");
                fprintf(objfile, "\timulq %%rcx, %%rax\n");
            }
        }
    }

    return left_type;
}

int SmpExpre(int inherited)
{
    int left_type = term(inherited); // obtain prior_type

    // Process addition and subtraction after all * and / operations.
    // Each iteration preserves left associativity: (a+b)-c becomes
    // (a+b) followed by subtraction with c.

        
    while(lookahead == '+' || lookahead == '-'){
        int oper = lookahead; // obtains current operand
        int original_left_type = left_type;
        int left_saved = 0;
        if(left_type == INT32 || left_type == INT64){
            fprintf(objfile, "\tpushq %%rax\n");
            left_saved = 8;
        } else if(left_type == FLT32){
            fprintf(objfile, "\tsubq $16, %%rsp\n");
            fprintf(objfile, "\tmovss %%xmm0, 0(%%rsp)\n");
            left_saved = 16;
        } else if(left_type == FLT64){
            fprintf(objfile, "\tsubq $16, %%rsp\n");
            fprintf(objfile, "\tmovsd %%xmm0, 0(%%rsp)\n");
            left_saved = 16;
        }
        match(oper); // match
        int right_type = term(inherited); // new possible type, obtained from T(); T1() + T2()
        int compatible_type = isCompat(left_type, right_type); // type checking

        if(!compatible_type){ // checks for semantic errors
            report_error(ERROR_INCOMPATIBLE_OPERANDS,
                         left_type, right_type, oper);
            if(left_saved)
                fprintf(objfile, "\taddq $%d, %%rsp\n", left_saved);
            left_type = 0;
            continue;
        }

        left_type = compatible_type; //if they are compatible, use the "compatibility" type

        if(left_type == FLT32 || left_type == FLT64){
            emit_float_arithmetic(original_left_type, right_type, left_type, oper, left_saved);
            continue;
        }

        
        if(left_type == INT32){
            
            //The right operand is in %ecx and the left operand is restored
            //from the stack into %eax.  The addl/subl instruction stores
            //the result back in %eax.
            fprintf(objfile, "\tmovl %%eax, %%ecx\n"); // move long (32 bits) from eax to ecx
            fprintf(objfile, "\tpopq %%rax\n"); // recover left operator, put on rax
            fprintf(objfile, oper == '+' ? "\taddl %%ecx, %%eax\n" : "\tsubl %%ecx, %%eax\n"); // choice of add or sub
        } else if(left_type == INT64){
            
              //Signed INT64 addition and subtraction use %rax and %rcx.
              //Sign-extend INT32 operands before combining them as INT64.
             
            if(right_type == INT32) 
                fprintf(objfile, "\tmovslq %%eax, %%rax\n"); // move from 32 bits eax to 64 rax, extends sign
            fprintf(objfile, "\tpopq %%rcx\n"); // recover left operator, put on rcx (for original_left_type != INT32)
            if(original_left_type == INT32)
                fprintf(objfile, "\tmovslq %%ecx, %%rcx\n"); // INT 32 left sides are stored in ecx, move from 32 to 64 rcx, extends sign
            fprintf(objfile, "\tmovq %%rax, %%r8\n"); // move from rax to r8, rax wil be used later on to save result
            fprintf(objfile, "\tmovq %%rcx, %%rax\n"); // move from rcx to rax
            fprintf(objfile, oper == '+' ? "\taddq %%r8, %%rax\n" : "\tsubq %%r8, %%rax\n"); // choice of add or sub
        }
    }

    return left_type;
}
int whatRELOP(void){
    //this function checks the lookahead to determine if it is a relop (relational operator)
    switch(lookahead){
        case GEQ:
        case NEQ:
        case LEQ:
        case '=':
        case '>':
        case '<':
            return lookahead;
    }
    return 0;
}
int isCompat(int acctype, int newtype){

    // isCompat() checks whether two types are compatible for arithmetic operations
	// returns the resulting type if they are compatible, or 0 if they are not
	
    // Check if both types are among the supported types (INT32, INT64, FLT32, FLT64)
	if((acctype != INT32 && acctype != INT64 &&
        acctype != FLT32 && acctype != FLT64) ||
       (newtype != INT32 && newtype != INT64 &&
        newtype != FLT32 && newtype != FLT64))
        return 0;
    
    // Determine the resulting type based on the compatibility rules
    if(acctype == FLT64 || newtype == FLT64 ||
       ((acctype == INT64 || newtype == INT64) &&
        (acctype == FLT32 || newtype == FLT32)))
        return FLT64; // If either is FLT64, or INT 64 with FLT32, result is FLT64
    if(acctype == FLT32 || newtype == FLT32)
        return FLT32; // If either is FLT32, result is FLT32
    if(acctype == INT64 || newtype == INT64)
        return INT64; // If either is INT64, result is INT64
    return INT32;  // If both are INT32, result is INT32
}

int isAssignable(int destination_type, int expression_type){
    //isAssignable() applies assignment-specific rules for :=.
    //It is intentionally separate from isCompat(), 
    //because assignment uses the destination type to decide if is allowed
  
    if(destination_type == VOID)
        return expression_type != 0; // VOID allows any non-zero type to be assigned to it
    if(destination_type == BOOL)
        return expression_type == BOOL; // BOOL allows only BOOL to be assigned to it
    switch(destination_type){ // For numeric types, check if the expression type is compatible with the destination type
        case INT32:
            return expression_type == INT32; // INT32 allows only INT32 to be assigned to it
        case INT64:
            return expression_type == INT32 || expression_type == INT64; // INT64 allows INT32 and INT64 to be assigned to it
        case FLT32:
            return expression_type == INT32 || expression_type == FLT32 || expression_type == FLT64; // FLT32 allows INT32, FLT32, and FLT64 to be assigned to it
        case FLT64:
            return expression_type == INT32 || expression_type == INT64 ||
                   expression_type == FLT32 || expression_type == FLT64;
    }
    return 0;
}

// Expre -> smpExpre [RELOP smpExpre]
int Expre(int priortype){
    /*
     * Expre implements:
     *   expression -> simple-expression [relational-op simple-expression]
     */

    int left_type = SmpExpre(priortype); //left_type is the type of the left operand, obtained from SmpExpre()
    int relop = whatRELOP(); 
    int left_saved = 0;
    int right_type, comparison_type; // comparison_type is the type resulting from comparing left_type and right_type
    const char *set_instruction;
    int is_real;

    if(!relop) // if relop is 0, then there is no relational operator
        return left_type;

    if(left_type == INT32 || left_type == INT64){ // if the left operand is an integer type, save it on the stack
        fprintf(objfile, "\tpushq %%rax\n");
        left_saved = 8; // 8 because we are saving a 64-bit value on the stack
    } else if(left_type == FLT32 || left_type == FLT64){ // '' floating-point type save ''
        fprintf(objfile, "\tsubq $16, %%rsp\n");
        fprintf(objfile, left_type == FLT32
            ? "\tmovss %%xmm0, 0(%%rsp)\n" 
            : "\tmovsd %%xmm0, 0(%%rsp)\n"); 
        left_saved = 16; // 16 because we are saving a 128-bit value on the stack (SSE registers are 128 bits)
    }

    match(relop); // match the relational operator
    right_type = SmpExpre(priortype); 

    comparison_type = isCompat(left_type, right_type); //compares the left and right types to determine if they are compatible for comparison
    if(!comparison_type){ //if they are not compatible
        if(left_saved) //and we saved the left operand on the stack, we need to clean it up
            fprintf(objfile, "\taddq $%d, %%rsp\n", left_saved);
        return 0;
    }

    is_real = comparison_type == FLT32 || comparison_type == FLT64; //flag to indicate if the comparison is between real (floating-point) types

    switch(relop){
        case '=':   set_instruction = "sete"; break;
        case NEQ:   set_instruction = "setne"; break;
        case '<':   set_instruction = is_real ? "setb" : "setl"; break;
        case LEQ:   set_instruction = is_real ? "setbe" : "setle"; break;
        case '>':   set_instruction = is_real ? "seta" : "setg"; break;
        case GEQ:   set_instruction = is_real ? "setae" : "setge"; break;
        default:
            fprintf(objfile, "\taddq $%d, %%rsp\n", left_saved);
            return 0;
    }

    if(comparison_type == INT32){
        fprintf(objfile, "\tmovl %%eax, %%ecx\n\tpopq %%rax\n\tcmpl %%ecx, %%eax\n");
    } else if(comparison_type == INT64){
        if(right_type == INT32)
            fprintf(objfile, "\tmovslq %%eax, %%rax\n");
        fprintf(objfile, "\tmovq 0(%%rsp), %%rcx\n\taddq $8, %%rsp\n");
        if(left_type == INT32)
            fprintf(objfile, "\tmovslq %%ecx, %%rcx\n");
        fprintf(objfile, "\tcmpq %%rax, %%rcx\n");
    } else {
        if(comparison_type == FLT32){
            if(right_type == INT32)
                fprintf(objfile, "\tcvtsi2ssl %%eax, %%xmm0\n");
            else if(right_type == INT64)
                fprintf(objfile, "\tcvtsi2ssq %%rax, %%xmm0\n");
            else if(right_type == FLT64)
                fprintf(objfile, "\tcvtsd2ss %%xmm0, %%xmm0\n");
        } else {
            if(right_type == INT32)
                fprintf(objfile, "\tcvtsi2sdl %%eax, %%xmm0\n");
            else if(right_type == INT64)
                fprintf(objfile, "\tcvtsi2sdq %%rax, %%xmm0\n");
            else if(right_type == FLT32)
                fprintf(objfile, "\tcvtss2sd %%xmm0, %%xmm0\n");
        }

        if(left_type == INT32){
            fprintf(objfile, "\tmovl 0(%%rsp), %%ecx\n");
            fprintf(objfile, comparison_type == FLT32
                ? "\tcvtsi2ssl %%ecx, %%xmm1\n"
                : "\tcvtsi2sdl %%ecx, %%xmm1\n");
        } else if(left_type == INT64){
            fprintf(objfile, "\tmovq 0(%%rsp), %%rcx\n");
            fprintf(objfile, comparison_type == FLT32
                ? "\tcvtsi2ssq %%rcx, %%xmm1\n"
                : "\tcvtsi2sdq %%rcx, %%xmm1\n");
        } else if(left_type == FLT32){
            fprintf(objfile, "\tmovss 0(%%rsp), %%xmm1\n");
            if(comparison_type == FLT64)
                fprintf(objfile, "\tcvtss2sd %%xmm1, %%xmm1\n");
        } else {
            fprintf(objfile, "\tmovsd 0(%%rsp), %%xmm1\n");
            if(comparison_type == FLT32)
                fprintf(objfile, "\tcvtsd2ss %%xmm1, %%xmm1\n");
        }
        fprintf(objfile, "\taddq $%d, %%rsp\n", left_saved);
        fprintf(objfile, comparison_type == FLT32
            ? "\tucomiss %%xmm0, %%xmm1\n"
            : "\tucomisd %%xmm0, %%xmm1\n");
    }

    fprintf(objfile, "\t%s %%al\n\tmovzbl %%al, %%eax\n", set_instruction);
    return BOOL;
}


//-----------------------------------------------------------------------------------------------

// match is the first interface connecting lexer and parser
void match(int required)
{
    if (lookahead == required) {
        lookahead = gettoken(source);
    } else if (lookahead != EOF) {
        if (isprint(lookahead)) {
            report_error(ERROR_TOKEN_MISMATCH_CHARACTER, lookahead, linenumber);
        } else {
            report_error(ERROR_TOKEN_MISMATCH_NUMBER, lookahead, linenumber);
        }
    }
}

