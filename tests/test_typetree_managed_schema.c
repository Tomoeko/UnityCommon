// SPDX-License-Identifier: GPL-3.0-only

#include "io/typetree.h"
#include "test_serialized_file_managed_values_support.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__, #condition);        \
            return false;                                                                          \
        }                                                                                          \
    } while (0)

static bool check_entry(SerializedFilePrefixSpan source, bool reference) {
    ByteStream stream;
    stream_init(&stream, source.data, source.size);
    TypeTreeType schema = {0};
    CHECK(!typetree_read_type(&schema, &stream, 22, true, reference));
    typetree_free_type(&schema);
    stream_init(&stream, source.data, source.size);
    CHECK(typetree_read_type_ex(&schema, &stream, 22, true, reference,
                                TYPETREE_SCHEMA_ALLOW_MANAGED_REGISTRY));
    CHECK(stream.position == source.size);
    CHECK(typetree_validate_schema_ex(&schema, TYPETREE_SCHEMA_ALLOW_MANAGED_REGISTRY));
    CHECK(!typetree_validate_schema(&schema));
    CHECK(!typetree_validate_schema_ex(&schema, UINT32_C(0x80000000)));
    CHECK(schema.node_count > 21);
    const int last = schema.node_count - 1;
    TypeTreeNode* placeholder = schema.nodes + last;
    CHECK(strcmp(placeholder->type_str, "ReferencedObjectData") == 0);
    CHECK(placeholder->byte_size == 0);
    const char* saved_name = placeholder->name_str;
    placeholder->name_str = NULL;
    CHECK(!typetree_validate_schema_ex(&schema, TYPETREE_SCHEMA_ALLOW_MANAGED_REGISTRY));
    placeholder->name_str = "other";
    CHECK(!typetree_validate_schema_ex(&schema, TYPETREE_SCHEMA_ALLOW_MANAGED_REGISTRY));
    placeholder->name_str = saved_name;
    placeholder->byte_size = 4;
    CHECK(!typetree_validate_schema_ex(&schema, TYPETREE_SCHEMA_ALLOW_MANAGED_REGISTRY));
    placeholder->byte_size = 0;
    const uint8_t saved_flags = schema.nodes[last - 20].type_flags;
    schema.nodes[last - 20].type_flags = 0;
    CHECK(!typetree_validate_schema_ex(&schema, TYPETREE_SCHEMA_ALLOW_MANAGED_REGISTRY));
    schema.nodes[last - 20].type_flags = saved_flags;
    schema.nodes[last - 14].byte_size = 4;
    CHECK(!typetree_validate_schema_ex(&schema, TYPETREE_SCHEMA_ALLOW_MANAGED_REGISTRY));
    schema.nodes[last - 14].byte_size = 8;

    const uint8_t empty = 0;
    stream_init(&stream, &empty, 0);
    TypeTreeValue value = {0};
    int node = 0;
    CHECK(!typetree_parse_value(&schema, &node, &stream, &value));
    CHECK(stream.position == 0 && node == 0);
    typetree_free_value(&value);
    typetree_free_type(&schema);
    stream_init(&stream, source.data, source.size);
    CHECK(!typetree_read_type_ex(&schema, &stream, 22, true, reference, UINT32_C(0x80000000)));
    CHECK(stream.position == 0);
    typetree_free_type(&schema);
    return true;
}

static bool check_fixture(const char* common_path, const char* file_path) {
    CommonFileBytes file = {0};
    CHECK(managed_test_read_fixture(common_path, file_path, &file));
    ManagedTestParents parents = {0};
    CHECK(managed_test_parents_create(file.data, file.size, &parents));
    const SerializedFileDirectoryView* directory =
        serialized_file_directory_view(&parents.directory);
    const SerializedFileMetadataTailView* tail = serialized_file_metadata_tail_view(&parents.tail);
    CHECK(directory && tail);
    size_t hosts = 0;
    for (size_t index = 0; index < directory->type_count; ++index) {
        const SerializedFileDirectoryTypeRow* row =
            serialized_file_directory_type(&parents.directory, index);
        CHECK(row);
        if (row->class_id_bits == 114U) {
            CHECK(check_entry(row->source, false));
            ++hosts;
        }
    }
    CHECK(hosts > 0 && tail->reference_type_count > 0);
    for (size_t index = 0; index < tail->reference_type_count; ++index) {
        const SerializedFileMetadataTailReferenceTypeRow* row =
            serialized_file_metadata_tail_reference_type(&parents.tail, index);
        CHECK(row && check_entry(row->source, true));
    }
    managed_test_parents_dispose(&parents);
    common_file_bytes_dispose(&file);
    CHECK(g_allocated_bytes == 0 && g_allocations_count == 0);
    return true;
}

int main(int argc, char** argv) {
    if (argc != 3 || !check_fixture(argv[1], argv[2])) {
        return 1;
    }
    puts("Managed registry schema admission passed; generic value decoding remains closed.");
    return 0;
}
