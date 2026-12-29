#define RECV_BUF_SIZE 4096

#include "server.h"
#include "protocol.h"
#include "persistence.h"
#include "kvstore.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static int write_all(int fd, const char *buf, size_t len){
    while(len > 0){
        ssize_t n = write(fd, buf, len);
        if(n <= 0){
            if(errno == EINTR) continue;
            return -1;
        }
        buf += n;
        len -= n;
    }
    return 1;
}

int server_start(const char *ip, int port){
    // 操作内核里的套接字的描述符/‘指针’
    int server_fd;
    int opt = 1;
    // 存放服务器地址的结构体,作用是通过fd把它存的信息拷贝给内核的套接字,本质中转站,用完即抛
    struct sockaddr_in addr;

    // AF_INET: IPv4, 
    // SOCK_STREAM: TCP, 
    // 0: default protocol
    // 默认协议一般根据前两者自动决定
    server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) { perror("socket"); return -1; }

    // setsockopt: 设置套接字选项
    // SO_REUSEADDR:允许地址重用, 避免 TIME_WAIT 导致的 bind 失败
    // opt是选项的值(通常是1/0, 1是启用, 0是关闭)
    // 而 sizeof(opt) 是选项值的大小, setsockopt会根据opt的长度读取opt指针的字节数
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        close(server_fd);
        return -1;
    }

    // 清零函数，类似于 = {0}; 的写法，参数分别是:取起始地址、每个字节填入什么做占位、写多长的字节
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;              // 协议簇
    addr.sin_port = htons((uint16_t)port);  // 端口号, htons负责大小端转换(网络一般用大端,而OS一般用小端)，此处是转化成大端
    // 把IP地址转化成4字节的二进制IPV4地址且保持大端序,AF_INET指IPv4,取地址是转化后放在哪
    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) { 
        perror("inet_pton"); 
        close(server_fd); 
        return -1; 
    }

    // 把fd和addr里的信息绑定,让内核知道fd对应的地址信息,这样fd才能被客户端访问
    // 注意绑定的时候内核会拷贝addr的信息给套接字,拷贝一次过后addr就无关心了
    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        close(server_fd);
        return -1;
    }

    // 监听会把C端的请求放在队列里,每次S端accept就从队列里取一个请求处理,第二个参数是backlog,即队列长度
    if (listen(server_fd, 10) < 0) {
        perror("listen");
        close(server_fd);
        return -1;
    }

    return server_fd;
}

int server_run(Node *head_node, int server_fd,int g_stop){
    printf("[server] listening, waiting for client...\n");
    fflush(stdout);

    while (g_stop == 0) {
        int client_fd;
        char reply[RECV_BUF_SIZE];
        char recv_buf[RECV_BUF_SIZE];
        size_t recv_len = 0;

        // accept: 从队列里取一个客户端请求,返回一个新的套接字描述符,用于和客户端通信
        // 三个参数是fd、存放客户端地址的结构体、存放客户端地址长度的变量
        client_fd = accept(server_fd, NULL, NULL);      // 此处填NULL是因为不关心客户端的地址信息,所以直接传NULL
        if (client_fd < 0) { perror("accept"); continue; }

        printf("connect successfully\n");

        while (1) {
            // 缓冲区满了还没遇到换行,说明单条命令超长,简单处理:断开
            if (recv_len >= sizeof(recv_buf) - 1) {
                printf("cmd is too long\n");
                close(client_fd);
                break;
            }

            // 把新数据追加到缓冲区末尾，只读到剩余可用空间
            ssize_t n = read(client_fd, recv_buf + recv_len, sizeof(recv_buf) - 1 - recv_len);
            if (n == 0) {
                // n==0: 对端关闭
                printf("the client disconnected\n");
                close(client_fd);
                break;
            }else if(n < 0){
                // n<0: error
                printf("read has failed\n");
                close(client_fd);
                break;
            }

            // 读n加n
            recv_len += (size_t)n;
            recv_buf[recv_len] = '\0';

            // 在本次收到的数据里按 '\n' 切出所有完整命令
            char *cursor = recv_buf;
            char *end    = recv_buf + recv_len;

            while (cursor < end) {
                char *nl = memchr(cursor, '\n', (size_t)(end - cursor));
                if (nl == NULL) {
                    break;            // 剩下的是半包，留在缓冲区
                }

                size_t line_len = (size_t)(nl - cursor);
                // 兼容 \r\n (回车加换行)
                if (line_len > 0 && cursor[line_len - 1] == '\r') {
                    line_len--;
                }

                // 拷贝成独立 C 字符串，避免处理时破坏 recv_buf
                char line[RECV_BUF_SIZE];
                memcpy(line, cursor, line_len);
                line[line_len] = '\0';

                // 逐条处理完整命令
                if (protocol_handle_line(head_node, line, reply, sizeof(reply)) > 0) {
                    write_all(client_fd, reply, strlen(reply));
                }

                cursor = nl + 1;      // 跳过已经处理的哪一行命令和行尾的\n
            }

            // 把还没处理完的半包前移到缓冲区开头(此处要预防前面缓冲区收到1.5条命令的情况)
            // consumed就是可能存在的.被消耗了的1.0整条命令,通过已读取的总长度-使用了的长
            // 度,剩下的就是0.5条命令(半包),用memove把剩下的0.5写入到recv_buf的开头处,便
            // 于下次读取一切正常,若本来就只有0.5条命令,那就直接等于无事发生,进入下一轮处理
            size_t consumed = (size_t)(cursor - recv_buf);
            if (consumed > 0) {
                size_t remaining = recv_len - consumed;
                if (remaining > 0) {
                    memmove(recv_buf, cursor, remaining);
                }
                recv_len = remaining;
            }
        }
        // 关闭当前客户端，继续等待下一个
        close(client_fd);
    }
    return 0;
}

void server_stop(int server_fd, Node *head_node)
{
    if (kv_save(head_node, "data/dump.rdb.tmp") == 0) {
        printf("save successfully\n");
        rename("data/dump.rdb.tmp","data/dump.rdb");
    } else {
        printf("save failed\n");
        unlink("data/dump.rdb.tmp");
    }

    if (server_fd >= 0) {
        close(server_fd);
    }
}