#pragma once
#include <lexer.h>
#include <tokens.h>

#define STSIZE 0x10000
#define MAXSCOPES STSIZE

enum _PARAM_MODE_ {
    PARAM_VALUE = 0,
    PARAM_VAR
};
#define MAXPARAMS 128

typedef struct _symtab_ {
    char name[MAXSTRLEN+1];
    int type; // = VOID, INT32... 
    int objtype; //might be subprogram or simple variable
    int offset; // signed offset from the owning frame's %rbp
    int param_mode; // PARAM_VALUE or PARAM_VAR (value or reference)
    int signature_id; // index of this routine's saved SIGNATURE
    int owner_scope_id; // SCOPE whose frame stores this variable or parameter
    int body_scope_id; // SCOPE for a routine's body; also used in its code label
    int parent_scope_id; // SCOPE of the routine where this routine was declared
    char paddle[4096]; //value and adicional stuff
    int lexlvl; // which lexical level it was declared on, helps to avoid redeclarations
} SYMTAB;

typedef struct {
    int type; // type required for one formal parameter
    int mode; // PARAM_VALUE or PARAM_VAR
} PARAMINFO;

typedef struct {
    int count; // number of valid entries in params
    PARAMINFO params[MAXPARAMS]; // formal parameters, kept in declaration order
} SIGNATURE;

/* * PONTO 9: metadata for one activation record. */
typedef struct {
    /*
     * A SCOPE describes one routine's activation record (its runtime stack
     * frame) and its place in the lexical nesting tree.
     */
    int parent_scope_id; // enclosing routine's SCOPE, or -1 for the main program
    int routine_descriptor; // SYMTAB index for this routine, or -1 for main
    int symbol_start_index; // first symbol to remove when this scope is released
    int local_bytes; // bytes reserved for locals and a function's result
    int frame_size; // local_bytes rounded up for stack alignment
    int parameter_count; // used to assign incoming parameter offsets
    int return_offset; // negative %rbp offset of a function's hidden result slot
    /*
     * Frame layout: static link at +16(%rbp), parameters at +24(%rbp) onward,
     * locals/result at negative offsets. Each slot occupies 8 bytes.
     */
} SCOPE;

extern SYMTAB symtab[STSIZE];
extern SIGNATURE signatures[STSIZE];
extern SCOPE scopes[MAXSCOPES];
extern int symtab_lookup(const char *varname);
extern int symtab_lookup_current(const char *varname);
extern int symtab_append(const char *varname);
extern int symtab_release(void);
extern void symtab_update_symbols_type(int i1, int i2, int type, int objtype);
extern int symtab_nextentry;
extern int scope_count;
extern int current_scope_id;
extern int symtab_scope_create(int parent_scope_id, int routine_descriptor);
extern int symtab_allocate_local(int symbol_index);
extern int symtab_allocate_parameter(int symbol_index);
extern int symtab_reserve_return_slot(int scope_id);
extern int symtab_finalize_scope(int scope_id);

extern int lexlvl; // lexical level, global variable, used to avoid redeclarations