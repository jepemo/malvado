/*
 *  ______        _                _
 * |  ___ \      | |              | |
 * | | _ | | ____| |_   _ ____  _ | | ___
 * | || || |/ _  | | | | / _  |/ || |/ _ \
 * | || || ( ( | | |\ V ( ( | ( (_| | |_| |
 * |_||_||_||_\_||_|_| \_/ \_||_\____|\___/
 *
 * malvado - A game engine inspired by DIV Games Studio.
 *
 * Created by Jeremías Pérez and contributors.
 * SPDX-License-Identifier: Apache-2.0
 * See LICENSE for details.
 */
#include "json.h"
#include "core/file_io.h"
#include "lauxlib.h"
#include "yyjson.h"
#include "malvado/malvado.h"
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

enum { JSON_MAX_DEPTH = 64,
       JSON_MAX_FIELDS = 4096, JSON_STACK_MARGIN = 16 };
typedef enum { JSON_UNTAGGED, JSON_ARRAY, JSON_OBJECT } JsonKind;

static const char null_registry_key;
static const char tags_registry_key;

void
malvado_json_push_null(lua_State *L)
{
    lua_rawgetp(L, LUA_REGISTRYINDEX, &null_registry_key);
}

int
malvado_json_is_null(lua_State *L, int index)
{
    if (lua_type(L, index) != LUA_TUSERDATA) return 0;
    malvado_json_push_null(L);
    int equal = lua_rawequal(L, index, -1);
    lua_pop(L, 1);
    return equal;
}

static JsonKind
json_kind(lua_State *L, int index)
{
    lua_rawgetp(L, LUA_REGISTRYINDEX, &tags_registry_key);
    lua_pushvalue(L, index);
    lua_rawget(L, -2);
    JsonKind kind = (JsonKind)lua_tointeger(L, -1);
    lua_pop(L, 2);
    return kind;
}

static void
json_mark_kind(lua_State *L, int index, JsonKind kind)
{
    index = lua_absindex(L, index);
    lua_rawgetp(L, LUA_REGISTRYINDEX, &tags_registry_key);
    lua_pushvalue(L, index);
    lua_pushinteger(L, kind);
    lua_rawset(L, -3);
    lua_pop(L, 1);
}

typedef struct { const char *text; size_t length; } JsonKey;
typedef struct JsonAllocation { struct JsonAllocation *next; } JsonAllocation;
typedef struct {
    yyjson_mut_doc *document;
    char *written;
    JsonAllocation *allocations;
    const void *ancestors[JSON_MAX_DEPTH];
    size_t budget;
    int pretty;
} EncodeWork;

static void *
work_alloc(lua_State *L, EncodeWork *work, size_t size)
{
    if (size > SIZE_MAX - sizeof(JsonAllocation)) luaL_error(L,"JSON allocation size overflow");
    JsonAllocation *allocation = malloc(sizeof(*allocation) + size);
    if (!allocation) luaL_error(L, "out of memory encoding JSON");
    allocation->next = work->allocations;
    work->allocations = allocation;
    return allocation + 1;
}

static void
work_cleanup(EncodeWork *work)
{
    free(work->written);
    yyjson_mut_doc_free(work->document);
    while (work->allocations) {
        JsonAllocation *next = work->allocations->next;
        free(work->allocations);
        work->allocations = next;
    }
}

static int
pcall_with_gc_paused(lua_State *L, int arguments, int results)
{
    /* A finalizer could change a table while the codec is traversing it. */
    int was_running = lua_gc(L, LUA_GCISRUNNING);
    if (was_running) lua_gc(L, LUA_GCSTOP);
    int status = lua_pcall(L, arguments, results, 0);
    if (was_running) lua_gc(L, LUA_GCRESTART);
    return status;
}

static void
budget_add(lua_State *L, EncodeWork *work, size_t size)
{
    if (size > MALVADO_JSON_MAX_BYTES - work->budget)
        luaL_error(L, "JSON output exceeds 4 MiB");
    work->budget += size;
}

static int
valid_utf8(const unsigned char *text, size_t length)
{
    for (size_t i = 0; i < length;) {
        unsigned char c = text[i++];
        if (c < 0x80) continue;
        uint32_t value;
        size_t extra;
        if (c >= 0xc2 && c <= 0xdf) {
            value = c & 0x1f;
            extra = 1;
        } else if (c >= 0xe0 && c <= 0xef) {
            value = c & 0x0f;
            extra = 2;
        } else if (c >= 0xf0 && c <= 0xf4) {
            value = c & 0x07;
            extra = 3;
        } else {
            return 0;
        }
        if (extra > length - i) return 0;
        for (size_t j = 0; j < extra; j++) {
            unsigned char d = text[i++];
            if ((d & 0xc0) != 0x80) return 0;
            value = (value << 6) | (d & 0x3f);
        }
        if ((extra == 1 && value < 0x80) || (extra == 2 && value < 0x800) ||
            (extra == 3 && value < 0x10000) || value > 0x10ffff ||
            (value >= 0xd800 && value <= 0xdfff)) return 0;
    }
    return 1;
}

static size_t
serialized_string_size(lua_State *L, const char *text, size_t length)
{
    if (length > MALVADO_JSON_MAX_BYTES - 2) luaL_error(L, "JSON output exceeds 4 MiB");
    if (!valid_utf8((const unsigned char *)text, length))
        luaL_error(L, "JSON strings must contain valid UTF-8");
    size_t size = 2;
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c == '"' || c == '\\' || c == '\b' || c == '\f' ||
            c == '\n' || c == '\r' || c == '\t') {
            size += 1;
        } else if (c < 0x20) {
            size += 5;
        }
    }
    return size + length;
}

static int
key_compare(const void *left, const void *right)
{
    const JsonKey *a = left, *b = right;
    size_t common = a->length < b->length ? a->length : b->length;
    int order = memcmp(a->text, b->text, common);
    return order ? order : (a->length > b->length) - (a->length < b->length);
}

typedef struct {
    size_t count;
    size_t maximum;
    size_t string_bytes;
    int has_integer;
    int has_string;
} TableShape;

static TableShape
inspect_table(lua_State *L, int index)
{
    index=lua_absindex(L,index);
    TableShape shape={0};
    lua_pushnil(L);
    while(lua_next(L,index)) {
        if (++shape.count > JSON_MAX_FIELDS) luaL_error(L, "JSON container has too many items");
        if (lua_isinteger(L, -2) && lua_tointeger(L, -2) > 0) {
            lua_Integer key = lua_tointeger(L, -2);
            shape.has_integer = 1;
            if ((uint64_t)key > SIZE_MAX) luaL_error(L, "JSON array index is too large");
            if ((size_t)key > shape.maximum) shape.maximum = (size_t)key;
        } else if (lua_type(L, -2) == LUA_TSTRING) {
            size_t length;
            const char *key = lua_tolstring(L, -2, &length);
            shape.has_string = 1;
            size_t key_size = serialized_string_size(L, key, length);
            if (key_size > SIZE_MAX - shape.string_bytes) luaL_error(L, "JSON object size overflow");
            shape.string_bytes += key_size;
            if (shape.string_bytes > MALVADO_JSON_MAX_BYTES) luaL_error(L, "JSON output exceeds 4 MiB");
        } else {
            luaL_error(L, "JSON table keys must be positive integers or strings");
        }
        lua_pop(L, 1);
    }
    return shape;
}

static int
shape_is_dense_array(TableShape shape)
{
    return !shape.has_string && shape.count==shape.maximum;
}

static yyjson_mut_val *encode_value(lua_State *, EncodeWork *, int, size_t);

static void
budget_container(lua_State *L, EncodeWork *work, TableShape shape, int array, size_t depth)
{
    size_t size = 2;
    /* Key bytes, item count and depth have already been checked. */
    if (shape.count) {
        size += shape.count - 1; /* Commas. */
        if (!array) {
            size += shape.count + shape.string_bytes; /* Colons and keys. */
            if (work->pretty) size += shape.count; /* Spaces after colons. */
        }
        if (work->pretty) {
            size += (1 + 2 * (depth + 1)) * shape.count;
            size += 1 + 2 * depth;
        }
    }
    budget_add(L, work, size);
}

static yyjson_mut_val *
encode_value(lua_State *L, EncodeWork *work, int index, size_t depth)
{
    index=lua_absindex(L,index);
    if(!lua_checkstack(L,JSON_STACK_MARGIN)) luaL_error(L,"cannot reserve Lua stack for JSON encoding");
    switch(lua_type(L,index)) {
    case LUA_TNIL:
        budget_add(L, work, 4);
        return yyjson_mut_null(work->document);
    case LUA_TBOOLEAN:
        budget_add(L, work, lua_toboolean(L, index) ? 4 : 5);
        return yyjson_mut_bool(work->document, lua_toboolean(L, index));
    case LUA_TSTRING: {
        size_t length;
        const char *text = lua_tolstring(L, index, &length);
        budget_add(L,work,serialized_string_size(L,text,length));
        return yyjson_mut_strncpy(work->document,text,length);
    }
    case LUA_TNUMBER: {
        /* Count at least one byte now; check yyjson's exact output after writing. */
        budget_add(L, work, 1);
        if (lua_isinteger(L, index)) return yyjson_mut_sint(work->document, (int64_t)lua_tointeger(L, index));
        double number = (double)lua_tonumber(L, index);
        if (!isfinite(number)) luaL_error(L, "JSON real must be finite");
        return yyjson_mut_real(work->document, number);
    }
    case LUA_TUSERDATA:
        if (malvado_json_is_null(L, index)) {
            budget_add(L, work, 4);
            return yyjson_mut_null(work->document);
        }
        luaL_error(L,"unsupported Lua userdata in JSON");
    case LUA_TTABLE: break;
    default: luaL_error(L,"unsupported Lua type in JSON");
    }
    if(depth>=JSON_MAX_DEPTH) luaL_error(L,"JSON nesting exceeds 64 levels");
    const void *identity=lua_topointer(L,index);
    for (size_t i = 0; i < depth; i++) {
        if (work->ancestors[i] == identity) luaL_error(L, "JSON table contains a cycle");
    }
    work->ancestors[depth]=identity;
    TableShape shape=inspect_table(L,index);
    JsonKind kind = json_kind(L, index);
    int dense = shape_is_dense_array(shape);
    int array = kind == JSON_ARRAY || (kind == JSON_UNTAGGED && shape.count && dense);
    if ((kind == JSON_ARRAY && !dense) || (kind == JSON_OBJECT && shape.has_integer) ||
        (kind == JSON_UNTAGGED && shape.has_integer && !dense))
        luaL_error(L, "JSON table has mixed or sparse keys, or conflicts with its explicit kind");
    budget_container(L,work,shape,array,depth);
    if(array) {
        yyjson_mut_val *result=yyjson_mut_arr(work->document);
        if(!result) luaL_error(L,"out of memory encoding JSON");
        for(size_t i=1;i<=shape.count;i++) {
            lua_rawgeti(L,index,(lua_Integer)i);
            yyjson_mut_val *child = encode_value(L, work, -1, depth + 1);
            lua_pop(L, 1);
            if(!child || !yyjson_mut_arr_append(result,child)) luaL_error(L,"out of memory encoding JSON");
        }
        return result;
    }
    size_t block_size;
    if(shape.count>SIZE_MAX/sizeof(JsonKey)) luaL_error(L,"JSON object too large");
    block_size=shape.count*sizeof(JsonKey);
    JsonKey *keys=work_alloc(L,work,block_size?block_size:1);
    size_t at = 0;
    lua_pushnil(L);
    while (lua_next(L, index)) {
        size_t length;
        const char *text = lua_tolstring(L, -2, &length);
        char *copy = work_alloc(L, work, length ? length : 1);
        if (length) memcpy(copy, text, length);
        keys[at++] = (JsonKey){copy, length};
        lua_pop(L, 1);
    }
    if(shape.count>1) qsort(keys,shape.count,sizeof(*keys),key_compare);
    yyjson_mut_val *result=yyjson_mut_obj(work->document);
    if(!result) luaL_error(L,"out of memory encoding JSON");
    for(size_t i=0;i<shape.count;i++) {
        /* yyjson borrows these key bytes. EncodeWork owns them through writing. */
        yyjson_mut_val *key = yyjson_mut_strn(work->document, keys[i].text, keys[i].length);
        lua_pushlstring(L, keys[i].text, keys[i].length);
        lua_rawget(L, index);
        yyjson_mut_val *child = encode_value(L, work, -1, depth + 1);
        lua_pop(L, 1);
        if(!key||!child||!yyjson_mut_obj_add(result,key,child)) luaL_error(L,"out of memory encoding JSON");
    }
    return result;
}

static int
encode_protected(lua_State *L)
{
    EncodeWork *work=lua_touserdata(L,lua_upvalueindex(1));
    int options=lua_gettop(L)>=2 && !lua_isnil(L,2) ? 2 : 0;
    if(options) {
        luaL_checktype(L,options,LUA_TTABLE);
        lua_pushnil(L);
        while(lua_next(L,options)) {
            size_t length=0;
            const char *key=lua_type(L,-2)==LUA_TSTRING?lua_tolstring(L,-2,&length):NULL;
            if(!key||length!=6||memcmp(key,"pretty",6)!=0) luaL_error(L,"unknown json_encode option");
            if(lua_type(L,-1)!=LUA_TBOOLEAN) luaL_error(L,"option 'pretty' must be boolean");
            work->pretty=lua_toboolean(L,-1);
            lua_pop(L,1);
        }
    }
    work->document=yyjson_mut_doc_new(NULL);
    if(!work->document) return luaL_error(L,"out of memory encoding JSON");
    yyjson_mut_val *root=encode_value(L,work,1,0);
    if(!root) return luaL_error(L,"out of memory encoding JSON");
    yyjson_mut_doc_set_root(work->document,root);
    yyjson_write_flag flags=work->pretty?YYJSON_WRITE_PRETTY|YYJSON_WRITE_PRETTY_TWO_SPACES:0;
    size_t length=0;
    yyjson_write_err error;
    work->written=yyjson_mut_write_opts(work->document,flags,NULL,&length,&error);
    if(!work->written) return luaL_error(L,"could not write JSON: %s",error.msg?error.msg:"writer error");
    if (length > MALVADO_JSON_MAX_BYTES) return luaL_error(L, "JSON output exceeds 4 MiB");
    lua_pushlstring(L,work->written,length);
    return 1;
}

int
malvado_json_encode(lua_State *L)
{
    if(lua_gettop(L)<1 || lua_gettop(L)>2) return luaL_error(L,"expected json_encode(value, options?)");
    int nargs=lua_gettop(L);
    EncodeWork work={0};
    lua_pushlightuserdata(L,&work);
    lua_pushcclosure(L,encode_protected,1);
    lua_pushvalue(L,1);
    if(nargs>1) lua_pushvalue(L,2);
    int status=pcall_with_gc_paused(L,nargs,1);
    work_cleanup(&work);
    if(status!=LUA_OK) return lua_error(L);
    return 1;
}

int
malvado_json_array(lua_State *L)
{
    if(lua_gettop(L)>1) return luaL_error(L,"expected json_array(table?)");
    if(lua_isnoneornil(L,1)) lua_newtable(L);
    else luaL_checktype(L,1,LUA_TTABLE);
    int table=lua_absindex(L,-1);
    TableShape shape=inspect_table(L,table);
    if(shape.count && !shape_is_dense_array(shape))
        return luaL_argerror(L,1,"expected a dense sequence table");
    json_mark_kind(L, table, JSON_ARRAY);
    return 1;
}

typedef struct {
    const MvContext *context;
    char *bytes;
    size_t length;
} AssetWork;

static int
decode_value(lua_State *L, yyjson_val *value, size_t depth)
{
    switch (yyjson_get_type(value)) {
    case YYJSON_TYPE_NULL:
        malvado_json_push_null(L);
        return 1;
    case YYJSON_TYPE_BOOL:
        lua_pushboolean(L, yyjson_get_bool(value));
        return 1;
    case YYJSON_TYPE_STR:
        lua_pushlstring(L, yyjson_get_str(value), yyjson_get_len(value));
        return 1;
    case YYJSON_TYPE_NUM: {
        if (yyjson_is_int(value)) {
            if (yyjson_is_sint(value)) {
                int64_t integer = yyjson_get_sint(value);
                if (integer < LUA_MININTEGER || integer > LUA_MAXINTEGER)
                    return luaL_error(L, "JSON integer is outside the Lua signed integer range");
                lua_pushinteger(L, (lua_Integer)integer);
                return 1;
            }
            uint64_t integer = yyjson_get_uint(value);
            if (integer > (uint64_t)LUA_MAXINTEGER)
                return luaL_error(L, "JSON integer is outside the Lua signed integer range");
            lua_pushinteger(L, (lua_Integer)integer);
            return 1;
        }
        double number = yyjson_get_num(value);
        if (!isfinite(number)) return luaL_error(L, "JSON real is not finite");
        lua_pushnumber(L, (lua_Number)number);
        return 1;
    }
    case YYJSON_TYPE_RAW: {
        const char *raw = yyjson_get_raw(value);
        size_t length = yyjson_get_len(value);
        /* yyjson leaves out-of-range numbers as raw tokens instead of rounding integers. */
        if (memchr(raw, '.', length) || memchr(raw, 'e', length) || memchr(raw, 'E', length))
            return luaL_error(L, "JSON real is not finite or representable");
        return luaL_error(L, "JSON integer is outside the Lua signed integer range");
    }
    case YYJSON_TYPE_ARR: {
        if (depth > JSON_MAX_DEPTH) return luaL_error(L, "JSON nesting exceeds 64 levels");
        size_t count = yyjson_arr_size(value);
        if (count > JSON_MAX_FIELDS) return luaL_error(L, "JSON array has too many values");
        lua_createtable(L, (int)count, 0);
        int table = lua_gettop(L), index = 1;
        json_mark_kind(L, table, JSON_ARRAY);
        yyjson_arr_iter iter = yyjson_arr_iter_with(value);
        yyjson_val *item;
        while ((item = yyjson_arr_iter_next(&iter))) {
            decode_value(L, item, depth + 1);
            lua_rawseti(L, table, index++);
        }
        return 1;
    }
    case YYJSON_TYPE_OBJ: {
        if (depth > JSON_MAX_DEPTH) return luaL_error(L, "JSON nesting exceeds 64 levels");
        size_t count = yyjson_obj_size(value);
        if (count > JSON_MAX_FIELDS) return luaL_error(L, "JSON object has too many fields");
        lua_createtable(L, 0, (int)count);
        int table = lua_gettop(L);
        json_mark_kind(L, table, JSON_OBJECT);
        yyjson_obj_iter iter = yyjson_obj_iter_with(value);
        yyjson_val *key;
        while ((key = yyjson_obj_iter_next(&iter))) {
            lua_pushlstring(L, yyjson_get_str(key), yyjson_get_len(key));
            lua_pushvalue(L, -1);
            lua_rawget(L, table);
            if (!lua_isnil(L, -1)) return luaL_error(L, "duplicate JSON object key");
            lua_pop(L, 1);
            yyjson_val *member = yyjson_obj_iter_get_val(key);
            decode_value(L, member, depth + 1);
            lua_rawset(L, table);
        }
        return 1;
    }
    default:
        return luaL_error(L, "invalid JSON value");
    }
}

typedef struct {
    yyjson_doc *document;
    const char *bytes;
    size_t length;
} DecodeWork;

static int
decode_document(lua_State *L, DecodeWork *work)
{
    if (work->length > MALVADO_JSON_MAX_BYTES) return luaL_error(L, "JSON input exceeds 4 MiB");
    if(!lua_checkstack(L,JSON_MAX_DEPTH*3+JSON_STACK_MARGIN)) return luaL_error(L,"cannot reserve Lua stack for JSON conversion");
    yyjson_read_err error;
    /* yyjson only modifies the input when YYJSON_READ_INSITU is set. */
    work->document=yyjson_read_opts((char *)work->bytes,work->length,YYJSON_READ_BIGNUM_AS_RAW,NULL,&error);
    if(!work->document) return luaL_error(L,"invalid JSON at byte %d: %s",(int)error.pos,error.msg?error.msg:"parse error");
    return decode_value(L,yyjson_doc_get_root(work->document),1);
}

static int
decode_protected(lua_State *L)
{
    return decode_document(L, lua_touserdata(L, lua_upvalueindex(1)));
}

static int
decode_run(lua_State *L, DecodeWork *work)
{
    lua_pushlightuserdata(L,work);
    lua_pushcclosure(L,decode_protected,1);
    return pcall_with_gc_paused(L,0,1);
}

int
malvado_json_decode_buffer(lua_State *L, char *bytes, size_t length)
{
    DecodeWork work={.bytes=bytes,.length=length};
    int status=decode_run(L,&work);
    yyjson_doc_free(work.document);
    return status;
}

int
malvado_json_decode(lua_State *L)
{
    if(lua_gettop(L)!=1 || lua_type(L,1)!=LUA_TSTRING) return luaL_error(L,"expected json_decode(text) with a string");
    size_t length;
    const char *bytes=lua_tolstring(L,1,&length);
    if (length > MALVADO_JSON_MAX_BYTES) return luaL_error(L, "JSON input exceeds 4 MiB");
    DecodeWork work={.bytes=bytes,.length=length};
    int status=decode_run(L,&work);
    yyjson_doc_free(work.document);
    if(status!=LUA_OK) return lua_error(L);
    return 1;
}

void
malvado_json_init(lua_State *L)
{
    lua_rawgetp(L,LUA_REGISTRYINDEX,&null_registry_key);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        (void)lua_newuserdatauv(L, 1, 0);
        lua_rawsetp(L, LUA_REGISTRYINDEX, &null_registry_key);
    } else {
        lua_pop(L, 1);
    }
    lua_rawgetp(L,LUA_REGISTRYINDEX,&tags_registry_key);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        lua_newtable(L);
        lua_pushliteral(L, "k");
        lua_setfield(L, -2, "__mode");
        lua_setmetatable(L, -2);
        lua_rawsetp(L, LUA_REGISTRYINDEX, &tags_registry_key);
    } else {
        lua_pop(L, 1);
    }
}

static int
asset_read_protected(lua_State *L)
{
    AssetWork *work = lua_touserdata(L, lua_upvalueindex(1));
    size_t format_length = 0;
    const char *path = lua_tostring(L, 1);
    const char *format = NULL;
    if (!lua_isnoneornil(L, 2)) format = luaL_checklstring(L, 2, &format_length);
    if (format && memchr(format, '\0', format_length)) return luaL_error(L, "asset_read format must not contain NUL bytes");
    if (format && (format_length != 4 || memcmp(format, "json", 4)))
        return luaL_error(L, "unknown asset_read format (expected 'json')");
    MvResult result = format
        ? malvado_asset_read_bounded(work->context, path, MALVADO_JSON_MAX_BYTES, &work->bytes, &work->length)
        : mv_asset_read(work->context, path, &work->bytes, &work->length);
    if (result != MV_OK) {
        const char *meaning = result == MV_NOT_FOUND ? "not found" :
            result == MV_INVALID_ARGUMENT ? "invalid path or argument" :
            result == MV_OUT_OF_MEMORY ? "out of memory" :
             result == MV_OVERFLOW ? (format ? "JSON input exceeds 4 MiB" : "file exceeds the 64 MiB limit") :
             "I/O error (expected a readable regular file)";
        return luaL_error(L, "%s", meaning);
    }
    if (!format) {
        lua_pushlstring(L, work->bytes, work->length);
        return 1;
    }
    DecodeWork decode = {.bytes = work->bytes, .length = work->length};
    int status = decode_run(L, &decode);
    yyjson_doc_free(decode.document);
    if (status != LUA_OK) return lua_error(L);
    return 1;
}

int
malvado_asset_read(lua_State *L, const MvContext *context)
{
    if (lua_gettop(L) < 1 || lua_gettop(L) > 2 || lua_type(L, 1) != LUA_TSTRING ||
        (!lua_isnoneornil(L, 2) && lua_type(L, 2) != LUA_TSTRING))
        return luaL_error(L, "expected asset_read(path, format?) with a string path and optional string format");
    size_t path_length;
    const char *path = lua_tolstring(L, 1, &path_length);
    if (memchr(path, '\0', path_length)) return luaL_error(L, "asset_read path must not contain NUL bytes");
    lua_settop(L, 2);
    size_t format_length=0;
    const char *requested_format=lua_type(L,2)==LUA_TSTRING?lua_tolstring(L,2,&format_length):NULL;
    int pause_gc=requested_format && format_length==4 && memcmp(requested_format,"json",4)==0;
    AssetWork work = {.context = context};
    lua_pushlightuserdata(L, &work);
    lua_pushcclosure(L, asset_read_protected, 1);
    lua_pushvalue(L, 1);
    lua_pushvalue(L, 2);
    int status = pause_gc ? pcall_with_gc_paused(L, 2, 1) : lua_pcall(L, 2, 1, 0);
    mv_asset_bytes_free(work.bytes);
    if (status == LUA_ERRMEM) return lua_error(L);
    if (status != LUA_OK) return luaL_error(L, "asset_read '%s': %s", path, lua_tostring(L, -1));
    return 1;
}
