#include "../src/lists.h"
#include "SDXtools.h"
#include "../vendor/zlib/zlib.h"
#include <cstdio>
#include <cstring>

static_assert(sizeof(void*) == 4, "The legacy configuration parser requires Win32.");
static_assert(sizeof(long) == 4, "SDXF requires 32-bit long values.");

bool is_two(const int& value)
{
    return value == 2;
}

bool test_lists()
{
    LI_List<int> list;
    int values[] = {3, 1, 2};
    for (int& value : values)
    {
        list.addTailInfo(value);
    }
    if (!list.sort())
    {
        return false;
    }
    int expected = 1;
    for (auto node = list.getFirst(); node; node = list.getNext())
    {
        if (node->info != expected++)
        {
            return false;
        }
    }
    if (expected != 4)
    {
        return false;
    }
    int* found = list.doForward(is_two);
    if (!found)
    {
        return false;
    }
    if (*found != 2)
    {
        return false;
    }
    found = list.doBackward(is_two);
    if (!found)
    {
        return false;
    }
    if (*found != 2)
    {
        return false;
    }
    while (auto node = list.remHead())
    {
        delete node;
    }
    return list.isEmpty();
}

bool test_sdxf()
{
    SDX_obj writer = {};
    writer.bufferSize = 4096;
    writer.dataType = SDX_OPT_NEW;
    SDX_init(&writer);
    if (writer.rc != SDX_RC_ok)
    {
        return false;
    }
    writer.chunkID = 100;
    writer.dataType = SDX_DT_structured;
    SDX_create(&writer);
    if (writer.rc != SDX_RC_ok)
    {
        SDX_free(&writer);
        return false;
    }
    char name[] = "folder/example.txt";
    writer.chunkID = 101;
    writer.dataType = SDX_DT_char;
    writer.data = reinterpret_cast<Byte*>(name);
    writer.dataLength = static_cast<long>(std::strlen(name));
    SDX_create(&writer);
    if (writer.rc != SDX_RC_ok)
    {
        SDX_free(&writer);
        return false;
    }
    writer.chunkID = 102;
    writer.dataType = SDX_DT_float;
    writer.fvalue = 5368709120.0;
    SDX_create(&writer);
    if (writer.rc != SDX_RC_ok)
    {
        SDX_free(&writer);
        return false;
    }
    SDX_leave(&writer);
    if (writer.rc != SDX_RC_ok)
    {
        SDX_free(&writer);
        return false;
    }
    FILE* file = std::tmpfile();
    if (!file)
    {
        SDX_free(&writer);
        return false;
    }
    bool ok = SDX_writeChunk(&writer, file);
    std::rewind(file);
    SDX_obj reader = {};
    if (ok)
    {
        ok = SDX_readChunk(&reader, file);
    }
    if (ok)
    {
        SDX_enter(&reader);
        char restored[64] = {};
        reader.data = reinterpret_cast<Byte*>(restored);
        reader.maxLength = sizeof(restored);
        SDX_extract(&reader);
        ok = reader.rc == SDX_RC_ok;
        if (ok)
        {
            ok = std::strcmp(name, restored) == 0;
        }
        if (ok)
        {
            SDX_next(&reader);
            SDX_extract(&reader);
            ok = reader.rc == SDX_RC_ok;
            if (ok)
            {
                ok = reader.fvalue == 5368709120.0;
            }
        }
    }
    if (reader.container)
    {
        SDX_free(&reader);
    }
    SDX_free(&writer);
    std::fclose(file);
    return ok;
}

bool test_zlib()
{
    const Bytef input[] = "sftps cache compression round trip";
    Bytef compressed[128] = {};
    Bytef restored[128] = {};
    uLongf compressed_size = sizeof(compressed);
    uLongf restored_size = sizeof(restored);
    if (compress2(compressed, &compressed_size, input, sizeof(input), 6) != Z_OK)
    {
        return false;
    }
    if (uncompress(restored, &restored_size, compressed, compressed_size) != Z_OK)
    {
        return false;
    }
    if (restored_size != sizeof(input))
    {
        return false;
    }
    return std::memcmp(input, restored, sizeof(input)) == 0;
}

int main()
{
    if (!test_lists())
    {
        std::puts("FAIL: list sorting and traversal");
        return 1;
    }
    if (!test_sdxf())
    {
        std::puts("FAIL: SDXF file round trip");
        return 1;
    }
    if (!test_zlib())
    {
        std::puts("FAIL: zlib round trip");
        return 1;
    }
    std::puts("PASS: lists, SDXF file round trip, and zlib round trip");
    return 0;
}
