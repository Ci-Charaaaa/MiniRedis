#ifndef SERVER_H
#define SERVER_H

#include "kvstore.h"
#include <signal.h>

// 创建 TCP 监听套接字,绑定 ip:port,进入 listen 状态
// 返回值:监听套接字 fd:失败返回 -1
int server_start(const char *ip, int port, int *epfd);

// 在 server_fd 上循环 accept 客户端，处理请求。
// 返回值：1 正常退出，-1 发生致命错误。
int server_run(Node *head_node, int server_fd, volatile sig_atomic_t *g_stop, int *epfd);

// 关闭监听套接字
void server_stop(int server_fd, Node *head_node);

#endif