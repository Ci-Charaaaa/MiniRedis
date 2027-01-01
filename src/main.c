#include <stdio.h>
#include <string.h>
#include "kvstore.h"
#include "persistence.h"
#include "protocol.h"
#include "server.h"
#include <stdlib.h>
#include <signal.h>
#include <errno.h>
#include <unistd.h>
#include <sys/wait.h>

// 判断SIGTIN是否出现
static volatile sig_atomic_t g_stop = 0;
// handler函数
static void on_sigint(int sig){
    (void)sig;
    g_stop = 1; 
}

// 接受命令行参数
int main(void) {

    // 拦截SIGINT
    signal(SIGINT,on_sigint);

    // 初始化
    Node *node = malloc(sizeof(Node));
    if(node == NULL) return 1;
    if(kv_load(node,"data/dump.rdb") < 0) kv_init(node);

    // 启动服务器
    int epfd = -1;
    int server_fd = server_start("127.0.0.1", 6379, &epfd);
    if (server_fd < 0) return 1;
    server_run(node, server_fd, &g_stop, &epfd);
    server_stop(server_fd, node);

    kv_free(node);

    printf("bye\n");
    return 0;

}