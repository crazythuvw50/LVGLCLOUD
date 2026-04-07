#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>

// 封装UDP客户端功能为一个线程函数
void *udp_client_task(void *arg) {
    // 1. 创建套接字
    int socket_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_fd == -1)
    {
        perror("socket： ");
        pthread_exit(NULL);
    }
    
    // 2. 要去设置服务端/接收端的IP地址和端口号
    struct sockaddr_in server_info;
    bzero(&server_info, sizeof(server_info));   // 初始化
    server_info.sin_family = AF_INET;   // 选择地址族为IPV4
    server_info.sin_port = htons(50000);    // 设置端口号50000，要用htons来转成网络端口号
    server_info.sin_addr.s_addr = inet_addr("192.168.103.118"); // 设置ip地址"192.168.103.243"，要用inet_addr来实现转成网络IP号
    socklen_t len = sizeof(struct sockaddr_in);
    
    // 3. 发送数据和接收服务器指令
    int Temperature;
    int Humidity;
    int SoilMoisture;
    int SoilTemperature;
    int CO2Concentration;
    int LightIntensity;
    int LED_value;
    int Buzzer_value;
    
    while(1)
    {
        printf("请输入要发送的数据：温度 湿度 土壤水分 土壤温度 CO2浓度 光照强度 LED 蜂鸣器\n");
        scanf("%d %d %d %d %d %d %d %d", &Temperature, &Humidity, &SoilMoisture, &SoilTemperature, &CO2Concentration, &LightIntensity, &LED_value, &Buzzer_value);
        sendto(socket_fd, &LED_value, sizeof(LED_value), 0, (struct sockaddr *)&server_info, len);   // UDP协议专属的发送数据函数
        sendto(socket_fd, &Buzzer_value, sizeof(Buzzer_value), 0, (struct sockaddr *)&server_info, len);   // UDP协议专属的发送数据函数
        sendto(socket_fd, &Temperature, sizeof(Temperature), 0, (struct sockaddr *)&server_info, len);   // UDP协议专属的发送数据函数
        sendto(socket_fd, &Humidity, sizeof(Humidity), 0, (struct sockaddr *)&server_info, len);   // UDP协议专属的发送数据函数
        sendto(socket_fd, &SoilMoisture, sizeof(SoilMoisture), 0, (struct sockaddr *)&server_info, len);   // UDP协议专属的发送数据函数
        sendto(socket_fd, &SoilTemperature, sizeof(SoilTemperature), 0 , (struct sockaddr *)&server_info, len);   // UDP协议专属的发送数据函数
        sendto(socket_fd, &CO2Concentration, sizeof(CO2Concentration), 0, (struct sockaddr *)&server_info, len);   // UDP协议专属的发送数据函数
        sendto(socket_fd, &LightIntensity, sizeof(LightIntensity), 0, (struct sockaddr *)&server_info, len);   // UDP协议专属的发送数据函数
       
    }
    
    close(socket_fd);   // 回收
    pthread_exit(NULL);
    return NULL;
}

int main(void) {
    // 创建UDP客户端线程
    pthread_t udp_thread;
    if (pthread_create(&udp_thread, NULL, udp_client_task, NULL) != 0) {
        perror("pthread_create");
        return -1;
    }
    // 分离线程，使其在结束时自动释放资源
    pthread_detach(udp_thread);
    
    // 模拟主程序运行
    while(1) {
        printf("主程序运行中...\n");
        sleep(2);
    }
    
    return 0;
}