#ifndef PERSISTENCE_H
#define PERSISTENCE_H

#include "kvstore.h"

#define KV_MAGIC 0x4244524Du

int kv_save(const Node *node, const char *filename);

int kv_load(Node *node, const char *filename);

#endif