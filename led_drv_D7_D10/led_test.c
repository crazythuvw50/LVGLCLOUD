#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

int main(void)
{
	//定义与驱动程序相同的数据格式
	char buf[2];
	//1.打开文件
	int fd = open("/dev/led_drv",O_RDWR);
	if(fd == -1)
	{
		perror("open");
		return -1;
	}
	
	//2.利用与驱动程序相同的接口，来达到调用驱动程序的接口效果
	while(1)
	{
		//  		7    8    9   10 
		// 对应的是 灯1  灯2  灯3  灯4
		buf[0] = 0; 
		buf[1] = 10;
		write(fd,buf,sizeof(buf));
		buf[0] = 1; //开灯
		buf[1] = 7;	
		write(fd,buf,sizeof(buf));
		sleep(1);
		
		buf[0] = 0; //关灯
		buf[1] = 7;
		write(fd,buf,sizeof(buf));
		buf[0] = 1; 
		buf[1] = 8;
		write(fd,buf,sizeof(buf));
		sleep(1);
		
		buf[0] = 0; //关灯
		buf[1] = 8;
		write(fd,buf,sizeof(buf));
		buf[0] = 1; 
		buf[1] = 9;
		write(fd,buf,sizeof(buf));
		sleep(1);
		
		buf[0] = 0; //关灯
		buf[1] = 9;
		write(fd,buf,sizeof(buf));
		buf[0] = 1; 
		buf[1] = 10;
		write(fd,buf,sizeof(buf));
		sleep(1);
	}
	
	
	
	
	//3.关闭文件
	 close(fd);
	return 0;
}