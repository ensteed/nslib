#include "rid.h"
#include "util.h"
#include "containers/string.h"
#include "hashfuncs.h"

namespace nslib
{

rid make_rid(const string &str)
{
    return {.id = hash_type(str, 0, 0)};
}

rid make_rid(const char *str)
{
    return {.id = hash_type(str, 0, 0)};
}

string to_str(const rid &id)
{
    return to_str(id.id);
}

rid generate_rid()
{
    return {.id = generate_unique_id()};
}

} // namespace nslib
