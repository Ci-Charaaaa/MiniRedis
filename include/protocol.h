#ifndef PROTOCOL_H
#define PROTOCOL_H

#include "kvstore.h"
#include <stddef.h>

// 处理一条已经去掉 '\n' 的完整请求。
// 成功解析并生成响应时返回 1 , reply 中是带 '\n' 的响应
// 无法处理时返回 -1
int protocol_handle_line(Node *head_node, const char *line,char *reply, size_t reply_size);

#endif