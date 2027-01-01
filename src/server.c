#define RECV_BUF_SIZE 4096
#define EVENTS_MAX_SIZE 64
#define _GNU_SOURCE

#include "server.h"
#include "protocol.h"
#include "persistence.h"
#include "kvstore.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/epoll.h>
#include <fcntl.h>

// static int write_all(int fd, const char *buf, size_t len){
//     while(len > 0){
//         ssize_t n = write(fd, buf, len);
//         if(n <= 0){
//             if(errno == EINTR) continue;
//             return -1;
//         }
//         buf += n;
//         len -= n;
//     }
//     return 1;
// }

typedef struct client_ctx {
    int fd;
    char recv_buf[RECV_BUF_SIZE];
    size_t recv_len;

    char send_buf[RECV_BUF_SIZE];
    size_t send_len;
    size_t send_pos;    // 下次要发送内容的在send_buf位置
}client_ctx;

// 设置非阻塞
static int set_nonblocking(int fd)
{
    // fcnlt,文件控制函数
    int flags = fcntl(fd, F_GETFL, 0);              // F_GETFL,获取fd的状态
    if (flags < 0) return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);  // F_SETFL,通过flags把fd的状态设置成非阻塞
}

int server_start(const char *ip, int port, int *epfd){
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

    // 将监听套接字设置为非阻塞
    if(set_nonblocking(server_fd)){
        perror("set_nonblocking server_fd");
        close(server_fd);
        return -1;
    }

    //创造一个epoll监视器
    *epfd = epoll_create1(0);
    if(*epfd < 0){
        perror("epoll_createl");
        close(*epfd);
        close(server_fd);
        return -1;
    }

    client_ctx *ctx = calloc(1, sizeof(client_ctx));
    ctx->fd = server_fd;

    // epoll_event即是该epollfd的 契约/配置 也是 数据的存放处
    // 每次epoll检测到变化,返回的数据结构就是epoll_event类型的变量
    struct epoll_event ev;
    ev.events = EPOLLIN;    // 声明该event的契约/配置 是什么类型的
    ev.data.ptr = ctx; // 存储用户自定义数据，往往是存个fd

    // epoll_ctl 则是把epoll_events绑定到epollfd上,并添加监听的模式，此处的ev实际上类似
    // 于sockaddr,用完即抛,区别是后续操作的时候还要用epoll_events的数组作为接收epoll监视
    // 结果的缓冲区,也就是当作数组使用
    // 参数: epollfd 监听的模式(分别是添加、修改、删除监听 监听的总fd event的地址)
    if(epoll_ctl(*epfd, EPOLL_CTL_ADD, server_fd, &ev)){
        perror("epoll_ctl");
        close(*epfd);
        close(server_fd);
        return -1;
    }
    
    return server_fd;
}

int server_run(Node *head_node, int server_fd, volatile sig_atomic_t *g_stop, int *epfd){
    printf("[server] listening, waiting for client...\n");
    fflush(stdout);

    int connect_count = 0;
    int reply_count = 0;

    while (1) {
        int client_fd;
        char reply[RECV_BUF_SIZE];

        struct epoll_event events[EVENTS_MAX_SIZE];

        // 在开始启用epoll_wait进行等待之前，先看看服务器是否被终止
        if(*g_stop != 0){
            printf("\nThe server will be turned off. Thanks for using it.\n");
            printf("Total accepted client count: %u\n", connect_count);
            printf("Total processed request count: %u\n", reply_count);
            break;
        }
        // 启用epoll开始检测清单里的fd的状态,通知内核去一个个处理有变化的fd(监视fd和n个客户端fd)的请求
        int n = epoll_wait(*epfd, events, EVENTS_MAX_SIZE, -1);
        if(n < 0){
            if(errno == EINTR) continue;
            perror("epoll_wait");
            break;
        }
        for(int i = 0; i <n; i++){
            // 按序提取一个监视fd,用于判定是新的客户端还是已经有了的
            client_ctx *ctx = (client_ctx *)events[i].data.ptr;
            int now_fd = ctx->fd;

            // 发现等于,即是新的客户端
            if(now_fd == server_fd){
                // accept: 从队列里取一个客户端请求,返回一个新的套接字描述符,用于和客户端通信
                // 三个参数是fd、存放客户端地址的结构体、存放客户端地址长度的变量
                client_fd = accept4(server_fd, NULL, NULL, O_NONBLOCK); // 此处填NULL是因为不关心客户端的地址信息,所以直接传NULL
                if (client_fd < 0){
                    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                    if (errno == EINTR) continue;
                    perror("accept4");
                    break; 
                }
                connect_count++;

                // 需要把新的fd加进epoll的清单里
                struct epoll_event ev;
                ev.events = EPOLLIN;    // 声明该event的契约/配置 是什么类型的
                // 初始化fd的缓冲区,缓存len等
                client_ctx *ctx = calloc(1, sizeof(client_ctx));
                ctx->fd = client_fd;
                ev.data.ptr = ctx;      // 存到epoll的event里

                if(epoll_ctl(*epfd, EPOLL_CTL_ADD, client_fd, &ev)){
                    perror("epoll_ctl");
                    close(client_fd);
                    continue;;
                }

                printf("connect successfully\n");
                // 新客户端加完即跳，进入下一环，不然后面会把本次循环的tem_fd当成client_fd使用导致崩溃
                continue;
            }

            // 客户端错误/挂断
            if (events[i].events & (EPOLLERR | EPOLLHUP)) {
                epoll_ctl(*epfd, EPOLL_CTL_DEL, now_fd, NULL);
                close(now_fd);
                free(ctx);
                ctx = NULL;
                printf("client fd=%d closed (err/hup)\n", now_fd);
                continue;
            }

            // 按位与看当前事件的状态包不包含可读(IN)
            if (events[i].events & EPOLLIN) {
                char *recv_buf = ctx->recv_buf;        // 注意:此处是指针,不带 [RECV_BUF_SIZE]
                size_t recv_len = ctx->recv_len;
                for(;;){
                    // 缓冲区满了还没遇到换行,说明单条命令超长,简单处理:断开
                    if (recv_len >= RECV_BUF_SIZE - 1) {
                        printf("cmd is too long\n");
                        goto read_error;
                    }

                    // 把新数据追加到缓冲区末尾，只读到剩余可用空间
                    ssize_t n = read(now_fd, recv_buf + recv_len, RECV_BUF_SIZE - 1 - recv_len);
                    if (n == 0) {
                        // n==0: 对端关闭
                        printf("the client disconnected\n");
                        epoll_ctl(*epfd, EPOLL_CTL_DEL, now_fd, NULL);
                        close(now_fd);
                        free(ctx);
                        ctx = NULL;
                        goto read_error;
                    }else if(n < 0){
                        // n<0: error
                        if (errno == EINTR) {
                            continue;  // 被信号打断，重试本次 read
                        }
                        if (errno == EAGAIN || errno == EWOULDBLOCK) {
                            // 正常：当前数据已经读完，回到 epoll_wait 等下次事件
                            break;
                        }
                        printf("read has failed\n");
                        perror("read");
                        epoll_ctl(*epfd, EPOLL_CTL_DEL, now_fd, NULL);
                        close(now_fd);
                        free(ctx);
                        ctx = NULL;
                        goto read_error;
                    }

                    // 读n加n
                    recv_len += (size_t)n;
                    recv_buf[recv_len] = '\0';

                    // 在本次收到的数据里按 '\n' 切出所有完整命令
                    char *cursor = recv_buf;
                    char *end    = recv_buf + recv_len;

                    while (cursor < end) {
                        // 找到第一个\n的位置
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

                        // 逐条处理完整命令,并把回复写到ctx里
                        if (protocol_handle_line(head_node, line, reply, sizeof(reply)) > 0) {
                            size_t reply_len = strlen(reply);

                            // 边界检查:追加不能写穿缓冲区
                            if (ctx->send_len + reply_len > sizeof(ctx->send_buf)) {
                                printf("send_buf full, drop one reply\n");
                                // 写满了,丢弃这一条回复
                                cursor = nl + 1;
                                continue;
                            } else {
                                // 首次追加时重置发送游标（send_len==0 说明是新一轮）
                                if (ctx->send_len == 0) {
                                    ctx->send_pos = 0;
                                }
                                memcpy(ctx->send_buf + ctx->send_len, reply, reply_len);
                                ctx->send_len += reply_len;   // 累加
                                reply_count++;
                            }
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
                    ctx->recv_len = recv_len;
                }
                if(ctx->send_pos < ctx->send_len){

                    struct epoll_event ev;
                    ev.events = EPOLLIN | EPOLLOUT;    // 声明该event的契约/配置 是什么类型的
                    ev.data.ptr = ctx;       // 存储用户自定义数据，往往是存个fd
                    // epoll_ctl成功返回0,即false,失败返回-1,if判定为true
                    if(epoll_ctl(*epfd, EPOLL_CTL_MOD, now_fd, &ev)){
                        perror("epoll_ctl");
                        epoll_ctl(*epfd, EPOLL_CTL_DEL, now_fd, &ev);
                        close(now_fd);
                        free(ctx);
                        ctx = NULL;
                        break;
                    }
                } 
                read_error:
            }
            // 加一个判断ctx,防止前面出现严重错误,客户端已被关闭还去去读ctx的情况
            if ((events[i].events & EPOLLOUT) && ctx != NULL) {
                // 循环写入
                while (ctx->send_pos < ctx->send_len) {
                    ssize_t n = write(ctx->fd, ctx->send_buf + ctx->send_pos, ctx->send_len - ctx->send_pos);
                    if (n > 0) ctx->send_pos += (size_t)n;      // 写入成功,继续写
                    else if (n < 0 && errno == EINTR) continue; // 被中断循环等待
                    else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break; // 写完了
                    else { printf("server write error\n"); break; }
                }
                if (ctx->send_pos == ctx->send_len) {
                    ctx->send_pos = ctx->send_len = 0;
                    struct epoll_event ev;
                    ev.events = EPOLLIN;           // 立刻切回只读
                    ev.data.ptr = ctx;
                    // 切换失败,删除
                    if(epoll_ctl(*epfd, EPOLL_CTL_MOD, ctx->fd, &ev)){
                        perror("epoll_ctl");
                        epoll_ctl(*epfd, EPOLL_CTL_DEL, now_fd, &ev);
                        close(now_fd);
                        free(ctx);
                        ctx = NULL;
                        break;
                    }
                }
            }
        }
    }
    if(*epfd >= 0){
        close(*epfd);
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