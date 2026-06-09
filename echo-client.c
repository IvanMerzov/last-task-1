#include <stdio.h>

#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>

#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <netinet/udp.h>
#include <arpa/inet.h>

#include <stdint.h>
#include <time.h>


int sock;
struct sockaddr_in server_addr;
struct in_addr client_ip;
int running = 1;

struct ip_header {

#if __BYTE_ORDER == __LITTLE_ENDIAN
    unsigned char ip_hl:4;
    unsigned char ip_v:4;

#elif __BYTE_ORDER == __BIG_ENDIAN
    unsigned char ip_v:4;
    unsigned char ip_hl:4;

#endif
    uint8_t ip_tos;
    uint16_t ip_len;
    uint16_t ip_id;
    uint16_t ip_off;
    uint8_t ip_ttl;
    uint8_t ip_p;
    uint16_t ip_sum;
    struct in_addr ip_src;
    struct in_addr ip_dst;
};

struct udp_header {
    uint16_t uh_sport;
    uint16_t uh_dport;
    uint16_t uh_ulen;
    uint16_t uh_sum;
};

struct ps_header {
    uint32_t source_address;
    uint32_t dest_address;
    uint8_t placeholder;
    uint8_t protocol;
    uint16_t udp_length;
};

uint16_t checksum_clalc(uint16_t *buffer, int length) {
    uint32_t sum = 0;
    while (length > 1) {
        sum += *buffer++;
        length -= 2;
    }
    if (length == 1) {
        sum += *(uint8_t *)buffer;
    }
    sum = (sum >> 16) + (sum & 0xFFFF);
    sum += (sum >> 16);
    return (uint16_t)(~sum);
}

void send_close_cl() {
    printf("Sending CLOSE...\n");
    char packet[4096];
    memset(packet, 0, 4096);
    
    struct ip_header *ip = (struct ip_header *)packet;
    struct udp_header *udp = (struct udp_header *)(packet + sizeof(struct ip_header));
    char *payload = packet + sizeof(struct ip_header) + sizeof(struct udp_header);
    
    const char *msg = "CLOSE";
    int msg_len = strlen(msg);
    
    udp->uh_sport = htons(8888);
    udp->uh_dport = htons(7777);
    udp->uh_ulen = htons(sizeof(struct udp_header) + msg_len);
    udp->uh_sum = 0;
    memcpy(payload, msg, msg_len);
    
    struct ps_header pseudo;
    pseudo.source_address = client_ip.s_addr;
    pseudo.dest_address = server_addr.sin_addr.s_addr;
    
    pseudo.placeholder = 0;
    pseudo.protocol = IPPROTO_UDP;
    pseudo.udp_length = htons(sizeof(struct udp_header) + msg_len);
    
    int total_udp = sizeof(struct udp_header) + msg_len;
    char *udp_data = malloc(total_udp);
    
    
    memcpy(udp_data, udp, sizeof(struct udp_header));
    memcpy(udp_data + sizeof(struct udp_header), payload, msg_len);
    
    int pseudo_size = sizeof(struct ps_header) + total_udp;
    char *pseudo_buf = malloc(pseudo_size);
    
    
    memcpy(pseudo_buf, &pseudo, sizeof(struct ps_header));
    memcpy(pseudo_buf + sizeof(struct ps_header), udp_data, total_udp);
    
    udp->uh_sum = checksum_clalc((uint16_t *)pseudo_buf, pseudo_size);
    free(udp_data);
    free(pseudo_buf);
    
    ip->ip_v = 4;
    ip->ip_hl = 5;
 ip->ip_tos = 0;
    ip->ip_len = htons(sizeof(struct ip_header) + sizeof(struct udp_header) + msg_len);
    ip->ip_id = htons(rand() % 65535);
    ip->ip_off = 0;
  ip->ip_ttl = 64;
    ip->ip_p = IPPROTO_UDP;
    ip->ip_sum = 0;
    ip->ip_src = client_ip;
    ip->ip_dst = server_addr.sin_addr;
    ip->ip_sum = checksum_clalc((uint16_t *)ip, sizeof(struct ip_header));
    
    struct sockaddr_in dest;
    dest.sin_family = AF_INET;
    dest.sin_addr = server_addr.sin_addr;
    
    sendto(sock, packet, ntohs(ip->ip_len), 0, (struct sockaddr *)&dest, sizeof(dest));
    usleep(100000);
}

void handle_signal(int sig) {
    if (sig == SIGINT || sig == SIGTERM) {
        send_close_cl();
        running = 0;
        close(sock);
        exit(0);
    }
}

void send_message(const char *message) {
    char packet[4096];
    memset(packet, 0, 4096);
    
    struct ip_header *ip = (struct ip_header *)packet;
    struct udp_header *udp = (struct udp_header *)(packet + sizeof(struct ip_header));
    char *payload = packet + sizeof(struct ip_header) + sizeof(struct udp_header);
    
    int msg_len = strlen(message);
    
    udp->uh_sport = htons(8888);
    udp->uh_dport = htons(7777);
    udp->uh_ulen = htons(sizeof(struct udp_header) + msg_len);
    udp->uh_sum = 0;
    memcpy(payload, message, msg_len);
    
    struct ps_header pseudo;
    pseudo.source_address = client_ip.s_addr;
    pseudo.dest_address = server_addr.sin_addr.s_addr;
    pseudo.placeholder = 0;
    pseudo.protocol = IPPROTO_UDP;
    pseudo.udp_length = htons(sizeof(struct udp_header) + msg_len);
    
    int total_udp = sizeof(struct udp_header) + msg_len;
    char *udp_data = malloc(total_udp);
    memcpy(udp_data, udp, sizeof(struct udp_header));
    memcpy(udp_data + sizeof(struct udp_header), payload, msg_len);
    
    int pseudo_size = sizeof(struct ps_header) + total_udp;
    char *pseudo_buf = malloc(pseudo_size);
    memcpy(pseudo_buf, &pseudo, sizeof(struct ps_header));
    memcpy(pseudo_buf + sizeof(struct ps_header), udp_data, total_udp);
    
    udp->uh_sum = checksum_clalc((uint16_t *)pseudo_buf, pseudo_size);
    free(udp_data);
    free(pseudo_buf);
    
    ip->ip_v = 4;
    ip->ip_hl = 5;
    ip->ip_tos = 0;

    ip->ip_len = htons(sizeof(struct ip_header) + sizeof(struct udp_header) + msg_len);
    ip->ip_id = htons(rand() % 65535);
    
    ip->ip_off = 0;
    ip->ip_ttl = 64;
    ip->ip_p = IPPROTO_UDP;
    
    ip->ip_sum = 0;
    ip->ip_src = client_ip;
    ip->ip_dst = server_addr.sin_addr;
    ip->ip_sum = checksum_clalc((uint16_t *)ip, sizeof(struct ip_header));
    
    struct sockaddr_in dest;
    dest.sin_family = AF_INET;
    dest.sin_addr = server_addr.sin_addr;
    
    if (sendto(sock, packet, ntohs(ip->ip_len), 0, (struct sockaddr *)&dest, sizeof(dest)) < 0) {
        perror("sendto");
    } else {
        printf("Sent: %s\n", message);
    }
}

void receive_response() {
    char buffer[4096];
    fd_set fds;
    struct timeval tv;
    
    FD_ZERO(&fds);
    FD_SET(sock, &fds);
    tv.tv_sec = 2;
    tv.tv_usec = 0;
    
    if (select(sock + 1, &fds, NULL, NULL, &tv) > 0) {
        int recv_len = recvfrom(sock, buffer, 4096, 0, NULL, NULL);
        if (recv_len > 0) {
            struct ip_header *ip = (struct ip_header *)buffer;
     size_t ip_header_len = ip->ip_hl * 4;
            
       
       
            if (ip->ip_p == IPPROTO_UDP && (size_t)recv_len >= ip_header_len + sizeof(struct udp_header)) {
                char *data = buffer + ip_header_len + sizeof(struct udp_header);
                int data_len = recv_len - (int)ip_header_len - sizeof(struct udp_header);
                if (data_len > 0) {
                    data[data_len] = '\0';
                    printf("Received: %s\n", data);
                }         }      }
    }
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
    fprintf(stderr, "Usage: %s <server_ip>\n", argv[0]);
        return 1;
    }
    
    signal(SIGINT, handle_signal);
    
    signal(SIGTERM, handle_signal);
    srand(time(NULL));
    
    sock = socket(AF_INET, SOCK_RAW, IPPROTO_UDP);
    if (sock < 0) {
      perror("socket");
        return 1;
    }
    
    int one = 1;
    if (setsockopt(sock, IPPROTO_IP, IP_HDRINCL, &one, sizeof(one)) < 0) {
      
        perror("setsockopt IP_HDRINCL");
        close(sock);
        return 1;
    }
    
    
    char local_buf[16];
    
    int temp_sock = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in serv;
    
    memset(&serv, 0, sizeof(serv));
    serv.sin_family = AF_INET;
    serv.sin_port = htons(7777);
    
    inet_pton(AF_INET, argv[1], &serv.sin_addr);
    connect(temp_sock, (struct sockaddr *)&serv, sizeof(serv));
    struct sockaddr_in loc;
   
    socklen_t loc_len = sizeof(loc);
   
    getsockname(temp_sock, (struct sockaddr *)&loc, &loc_len);
    client_ip = loc.sin_addr;
    close(temp_sock);
    
memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    
    server_addr.sin_port = htons(7777);
    inet_pton(AF_INET, argv[1], &server_addr.sin_addr);
    
    printf("Client started\n");
    printf("Server: %s:%d\n", argv[1], 7777);
    
    char input[4096];
    while (running) {
        printf("\nEnter message: ");
        fflush(stdout);
        if (fgets(input, sizeof(input), stdin) == NULL) break;
     input[strcspn(input, "\n")] = '\0';
        if (strcmp(input, "quit") == 0) break;
        if (strlen(input) > 0) {
            send_message(input);
            receive_response();
        }
    }
  send_close_cl();
    close(sock);
    return 0;
}
