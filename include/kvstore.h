#ifndef KVSTORE_H
#define KVSTORE_H
#define KV_MAGIC 0x4244524Du

#include <stdbool.h>

typedef struct {
	char *key;
	char *value;

} Entry;

typedef struct Node {
	bool is_head;
	Entry *value;
	struct Node *next_node;


} Node;

void kv_init(Node *head_node);
void kv_free(Node *head_node);
int kv_save(const Node *node, const char *filename);
int kv_load(Node *node, const char *filename);


int kv_set(Node *head_node, const char *key, const char *value);
const char *kv_get(const Node *head_node, const char *key);
void kv_dele(Node *head_node, char *key);

#endif


