#include <symtab.h>
#include <string.h>

//define symtab per se
SYMTAB symtab[STSIZE];

//define symtab per se
SIGNATURE signatures[STSIZE];
SCOPE scopes[MAXSCOPES];

//symtab sentinels
int symtab_nextentry = 0;
int scope_count = 0;
int current_scope_id = -1;

int symtab_lookup(const char *varname) // search all of symtab for a given symtab
{
    for (int i = symtab_nextentry - 1; i >= 0; i--) {
        if (strcmp(symtab[i].name, varname) == 0)
            return i;
    }

    return -1;
}

int symtab_lookup_current(const char *varname) // lookup current lexical level/ scope
{
    for (int i = symtab_nextentry - 1; i >= 0; i--) {
        if (symtab[i].owner_scope_id != current_scope_id)
            continue;

        if (strcmp(symtab[i].name, varname) == 0)
            return i;
    }

    return -1;
}

int symtab_append(const char *varname) // add symbol with a given name, initiaized with most dummy values 
{
    if (symtab_nextentry >= STSIZE)
        return -1;

    int index = symtab_nextentry++;

    strcpy(symtab[index].name, varname);

    symtab[index].type = 0;
    symtab[index].objtype = 0;
    symtab[index].lexlvl = lexlvl;
    symtab[index].param_mode = PARAM_VALUE;
    symtab[index].offset = 0;
    symtab[index].signature_id = -1;
    symtab[index].owner_scope_id = current_scope_id;
    symtab[index].body_scope_id = -1;
    symtab[index].parent_scope_id = -1;
    return index;
}

int symtab_scope_create(int parent_scope_id, int routine_descriptor) // per-scope parameter, local, and return-slot allocation
{
    int scope_id;

    if (scope_count >= MAXSCOPES)
        return -1;

    /* Scope IDs are stable: generated code can still refer to them later. */
    scope_id = scope_count++;
    scopes[scope_id].parent_scope_id = parent_scope_id;
    scopes[scope_id].routine_descriptor = routine_descriptor;
    /* Remember where this scope's symbols begin so they can be released later. */
    scopes[scope_id].symbol_start_index = symtab_nextentry;
    scopes[scope_id].local_bytes = 0;
    scopes[scope_id].frame_size = 0;
    scopes[scope_id].parameter_count = 0;
    scopes[scope_id].return_offset = 0;
    return scope_id;
}

int symtab_allocate_local(int symbol_index) // allocate a symbol in a given scope
{
    SCOPE *scope;

    if (symbol_index < 0 || symbol_index >= symtab_nextentry || current_scope_id < 0 || current_scope_id >= scope_count)
        return -1;

    scope = &scopes[current_scope_id];
    /* Locals grow down from %rbp: first local is at -8, next at -16, etc. */
    scope->local_bytes += 8;
    /* Record which frame contains the value; code generation uses this to find it. */
    symtab[symbol_index].owner_scope_id = current_scope_id;
    symtab[symbol_index].offset = -scope->local_bytes;
    return 0;
}

int symtab_allocate_parameter(int symbol_index) //save parameters for functions and procedures declaration
{
    SCOPE *scope;

    if (symbol_index < 0 || symbol_index >= symtab_nextentry || current_scope_id < 0 || current_scope_id >= scope_count)
        return -1;

    scope = &scopes[current_scope_id];
    /*
     * The caller places the first parameter at +24(%rbp), after the return
     * address and static link. Each following parameter uses the next 8-byte slot.
     */
    symtab[symbol_index].owner_scope_id = current_scope_id;
    symtab[symbol_index].offset = 24 + scope->parameter_count * 8;
    scope->parameter_count++;
    return symtab[symbol_index].offset;
}

int symtab_reserve_return_slot(int scope_id) // allow for return, for function
{
    SCOPE *scope;

    if (scope_id < 0 || scope_id >= scope_count)
        return 0;

    scope = &scopes[scope_id];
    /* Functions use a hidden local slot for the value assigned to their name. */
    scope->local_bytes += 8;
    scope->return_offset = -scope->local_bytes;
    return scope->return_offset;
}

int symtab_finalize_scope(int scope_id) // end scope
{
    if (scope_id < 0 || scope_id >= scope_count)
        return -1;

    /* Round up to a multiple of 16 so the generated stack frame stays aligned. */
    scopes[scope_id].frame_size = (scopes[scope_id].local_bytes + 15) & ~15;
    return scopes[scope_id].frame_size;
}



int symtab_release(void) // remove from symtab
{
    if (current_scope_id < 0 || current_scope_id >= scope_count)
        return -1;

    /*
     * Remove this scope's names from the active symbol table. The SCOPE itself
     * is not deleted: emitted code still needs its parent and frame metadata.
     */
    return symtab_nextentry = scopes[current_scope_id].symbol_start_index;
}


void symtab_update_symbols_type(int i1, int i2, int type, int objtype){ //batch update for types in symtab
    for( int i = i1; i < i2; i++){
        symtab[i].type = type;
        symtab[i].objtype = objtype;
        //symtab[i].lexlvl = lexlvl;
    }
}