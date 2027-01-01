#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>


int main(int argc, char *argv[])
{
    // 创建套接字的描述符，用于操作套接字以及和服务器通信 
    int sock_fd;
    struct sockaddr_in server_addr;
    int opt = 1;

    if(argc != 3 ){
        printf("参数数量不正确,请提交IP和端口,并以空格分割\n");
        return -1;
    }

    char *ip = argv[1];
    int port = atoi(argv[2]);

    char *cmd;
    char line[4096];
    char reply[4096];

    // 创建套接字，指定协议簇为IPv4，类型为TCP流式套接字，协议为默认
    sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        perror("socket");
        return -1;
    }
    
    // 配置套接字选项，允许地址重用，避免TIME_WAIT导致的绑定失败
    if(setsockopt(sock_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0){
        perror("setsockopt");
        close(sock_fd);
        return -1;
    }

    // 填充地址和端口等信息
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons((uint16_t)port);
    if(inet_pton(AF_INET, ip, &server_addr.sin_addr) <= 0){
        perror("inet_pton");
        close(sock_fd);
        return -1;
    }

    // connect会自动隐式给fd分配本地地址端口,然后再根据addr里的内容
    // 给fd操作的哪个socket加上一条远端连接
    if(connect(sock_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0 ){
        perror("connect");
        close(sock_fd);
        return -1;
    }


    while (1) {

        // 加入抬头
        printf("miniredis> ");
        fflush(stdout);     // 让抬头立刻发出去

        //fgets: 存到哪里 存多少字节 从什么流读取(此处是in输入流)
        if(fgets(line, sizeof(line), stdin) == NULL) break;

        char save[256];
        strcpy(save, line);

        // 去掉换行——用户按enter会导致行尾多一个/n,读取时要扔掉
        line[strcspn(line, "\n")] = '\0';
        cmd = strtok(line, " \t");          //strtok是按分隔符切割字符串

        if (cmd == NULL){
            printf("usage: SET|GET|EXIT|DEL\n       Use ; to separate multiple commands\n");
            continue;          // 空行
        } 

        if(strcmp(cmd, "EXIT") == 0){
            printf("thanks for u use \nbye \n");
            break;
        }
        strcpy(line, save);

        // 把所有';'都换成\n
        for(int i = 0; line[i]; i++){
            if(line[i] == ';'){
                line[i] = '\n';
            }
        }

        // 计算非空的分段有几条,以获得真实命令数量
        int cmd_count = 0;
        char *p = line;
        while (*p) {
            while (*p == '\n' || *p == ' ' || *p == '\t') p++;   // 跳过空白/空行
            if (*p == '\0') break;
            // 加一次
            cmd_count++;
            // 只要不是\n就跳过，直到遇到\n才进入下一次循环与计数
            while (*p && *p != '\n') p++;
        }

        size_t len = strlen(line);
        if(line[len - 1] != '\n'){
            if (len + 1 >= sizeof(line)){
                printf("cmd is too long\n");
                continue;
            }
            line[len] = '\n';
            line[len + 1] = '\0';
        }

        // write把数据写进客户端内核socket的发送缓冲区,内核把数据按TCP发到服务器内核的接收缓冲区
        // 连接本身是之前客户端显式调用connect()、服务器调用listen()后,由三次握手建立的;服务器
        // accept()从监听队列取出这个已完成的连接,返回服务器本地的新 fd client_fd,服务器随后用
        // read(client_fd...)读客户端发来的数据,再write(client_fd, ...)把回复发回;客户端用 
        // read(sock_fd, ...) 读回复
        write(sock_fd, line, strlen(line));

        // 初始化一下
        memset(reply, 0, sizeof(reply));
        size_t used = 0;
        int received = 0;

        while (received < cmd_count) {
            // 通过fd从本地接收缓冲区里读服务器的回复内容,循环读取直到读到\n为止
            ssize_t n = read(sock_fd, reply + used,sizeof(reply) - 1 - used);
            if (n <= 0) {
                printf("the server had disconnected!\n");
                close(sock_fd);
                return 1;
            }

            used += (size_t)n;
            reply[used] = '\0';

            received = 0;
            for(size_t i = 0; i < used; i++){
                if(reply[i] == '\n') received++;
            }
        }
        printf("%s", reply);   
    }

    close(sock_fd);
    return 1;

}






