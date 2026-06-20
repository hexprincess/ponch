/* Compile: gcc -O2 -pthread -Wall main.c -o main
 Stop: Ctrl+C or type '!!!'
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <signal.h>
#include <termios.h>
#include <unistd.h>
#include <sys/wait.h>

volatile int stop=0;
char magic[]="!!!";
int pos=0;
struct termios old;

void
cpu_burn(void){
        __asm__ volatile(
                "1:\n"
                "mov $0xFFFFFFFF, %%rax\n"
                "mov %%rax, %%rbx\n"
                "mov %%rax, %%rcx\n"
                "mov %%rax, %%rdx\n"
                "imul %%rax, %%rbx\n"
                "xor %%rcx, %%rdx\n"
                "dec %%rax\n"
                "jnz 1b\n"
                "jmp 1b\n"
                :
                :
                :"rax","rbx","rcx","rdx","memory"
        );
}

void*
cpu_thread(void*arg){
        (void)arg;
        cpu_burn();
        return NULL;
}

void*
cache_thread(void*arg){
        (void)arg;
        size_t sz=10*1024*1024;
        volatile char*mem=malloc(sz);
        for(size_t i=0;i<sz;i++)mem[i]=i%256;
        while(!stop){
                for(size_t i=0;i<sz;i+=128){
                        volatile char x=mem[i];
                        (void)x;
                }__asm__ volatile("wbinvd":::"memory");
        }free((void*)mem);
        return NULL;
}

void*
mem_thread(void*arg){
        (void)arg;
        void**ptrs=malloc(200*sizeof(void*));
        int idx=0;
        size_t total=0;

        while(!stop&&total<2UL*1024*1024*1024){
                void*p=malloc(10*1024*1024);
                if(p){
                        memset(p,0xAA,10*1024*1024);
                        ptrs[idx++]=p;
                        total+=10*1024*1024;
                }usleep(1000);
        }for(int i=0;i<idx;i++)free(ptrs[i]);
        free(ptrs);
        return NULL;
}

void
fork_bomb(void){
        int children[100];
        int cnt=0;

        while(!stop&&cnt<100){
                pid_t pid=fork();
                if(pid==0){
                        while(!stop)cpu_burn();
                        exit(0);
                }else if(pid>0){
                        children[cnt++]=pid;
                        usleep(5000);
                }
        }while(!stop)usleep(100000);
        for(int i=0;i<cnt;i++)kill(children[i],SIGTERM);
}

void*
secret_listener(void*arg){
        (void)arg;
        struct termios tio;
        tcgetattr(0,&tio);
        tio.c_lflag&=~(ICANON|ECHO);
        tio.c_cc[VMIN]=1;
        tio.c_cc[VTIME]=0;
        tcsetattr(0,TCSANOW,&tio);

        char c;
        while(!stop){
                if(read(0,&c,1)==1){
                        if(c==magic[pos]){
                                pos++;
                                if(pos==3)stop=1;
                        }else pos=0;
                }usleep(10000);
        }return NULL;
}

void
sig_handler(int sig){
        (void)sig;
        stop=1;
}

int main(void){
        signal(SIGINT,sig_handler);
        signal(SIGTERM,sig_handler);
        tcgetattr(0,&old);

        pthread_t threads[50];
        int cnt=0;
        int cores=sysconf(_SC_NPROCESSORS_ONLN);

        for(int i=0;i<cores+2;i++)pthread_create(&threads[cnt++],NULL,cpu_thread,NULL);
        pthread_create(&threads[cnt++],NULL,cache_thread,NULL);
        pthread_create(&threads[cnt++],NULL,mem_thread,NULL);
        pthread_create(&threads[cnt++],NULL,secret_listener,NULL);

        pid_t bomb_pid=fork();
        if(bomb_pid==0){
                fork_bomb();
                exit(0);
        }while(!stop)usleep(100000);
        if(bomb_pid>0)kill(bomb_pid,SIGTERM);
        tcsetattr(0,TCSANOW,&old);
        sleep(1);
        return 0;
}
