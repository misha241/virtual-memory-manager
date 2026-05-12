#include <stdio.h>
#include <stdlib.h>

#define PAGE_SIZE 256
#define PT_ENTRIES 256
#define TLB_SIZE 16
#define MAX_FRAMES 256

int pt_frame[PT_ENTRIES];
int pt_valid[PT_ENTRIES];
int tlb_page[TLB_SIZE];
int tlb_frame[TLB_SIZE];
int tlb_used[TLB_SIZE];
int tlb_pos = 0;

signed char phys_mem[MAX_FRAMES * PAGE_SIZE];

int frame_page[MAX_FRAMES]; 
int frame_time[MAX_FRAMES];  
int free_frame = 0;
int frame_limit = MAX_FRAMES;  
int lru_clock = 0;   
int addr_count = 0;
int fault_count = 0;
int hit_count = 0;

void init_state(void){
    int i;
    for (i = 0; i < PT_ENTRIES; i++){
        pt_frame[i] = -1;
        pt_valid[i] = 0;
    }
    for (i = 0; i < TLB_SIZE; i++){
        tlb_page[i] = -1;
        tlb_frame[i] = -1;
        tlb_used[i] = 0;
    }
    for (i = 0; i < MAX_FRAMES; i++){
        frame_page[i] = -1;
        frame_time[i] = 0;
    }
    free_frame = 0;
    tlb_pos = 0;
    lru_clock = 0;
    addr_count = 0;
    fault_count = 0;
    hit_count = 0;
}
int tlb_find(int page){
    for (int i =0; i < TLB_SIZE; i++){
        if (tlb_used[i] && tlb_page[i] == page){
            return tlb_frame[i];
        }
    }
    return -1;
}

void tlb_put(int page, int frame){
    tlb_page[tlb_pos] = page;
    tlb_frame[tlb_pos] = frame;
    tlb_used[tlb_pos] = 1;
    tlb_pos = (tlb_pos + 1) % TLB_SIZE;
}

void tlb_invalidate(int page){
    int i;
    for (i = 0; i < TLB_SIZE; i++){
        if (tlb_used[i] && tlb_page[i] == page){
            tlb_used[i] = 0;
            tlb_page[i] = -1;
            tlb_frame[i] = -1;
        }
    }
}

int get_lru(void){
    int idx = 0;
    int min_time = frame_time[0];
    int i;
    for (i = 1; i < frame_limit; i++){
        if (frame_time[i] < min_time){
            min_time = frame_time[i];
            idx = i;
        }
    }
    return idx;
}

int load_page(int page, FILE *store){
    int frame;
    long pos;
    size_t read_bytes;

    if (free_frame < frame_limit){
        frame = free_frame;
        free_frame++;
    } else{
        frame = get_lru();
        if (frame_page[frame] >= 0){
            int old_page = frame_page[frame];
            pt_valid[old_page] = 0;
            pt_frame[old_page] = -1;
            tlb_invalidate(old_page);
        }
    }
    pos = (long)page * PAGE_SIZE;
    if (fseek(store, pos, SEEK_SET) != 0){
        return -1;
    }
    read_bytes = fread(&phys_mem[frame * PAGE_SIZE], sizeof(signed char), PAGE_SIZE, store);
    if (read_bytes != PAGE_SIZE){
        return -1;
    }
    pt_frame[page] = frame;
    pt_valid[page] = 1;
    frame_page[frame] = page;
    fault_count++;

    return frame;
}
int resolve(int logical, FILE *store, signed char *value_out){
    unsigned short a16;
    int page, offset;
    int frame;
    addr_count++;
    lru_clock++;

    a16 = (unsigned short)(logical & 0xFFFF);
    page = (a16 >> 8) & 0xFF;
    offset = a16 & 0xFF;
    frame = tlb_find(page);
    if (frame != -1){
        hit_count++;
    } else{
        if (pt_valid[page]){
            frame = pt_frame[page];
        }else{
            frame = load_page(page, store);
            if (frame < 0){
                return -1;
            }
        }
        tlb_put(page, frame);
    }
    frame_time[frame] = lru_clock;

    int phys = frame * PAGE_SIZE + offset;
    *value_out = phys_mem[phys];
    return phys;
}
int main(int argc, char *argv[]){
    FILE *back_fp;
    FILE *addr_fp;
    FILE *out_fp;
    const char *out_name;
    int frames_arg;
    int logical;
    signed char value;
    double pf_rate, hit_rate;
    if (argc != 4){
        printf("Usage: %s <frames> <backing_store> <addresses_file>\n", argv[0]);
        return 1;
    }
    frames_arg = atoi(argv[1]);
    frame_limit = frames_arg;
    if (frame_limit < 1){
        frame_limit = 1;
    }
    if (frame_limit > MAX_FRAMES){
        frame_limit = MAX_FRAMES;
    }
    if (frames_arg == 256){
        out_name = "output256.csv";
    } else if (frames_arg == 128) {
        out_name = "output128.csv";
    }else{
        out_name = "output.csv";
    }

    back_fp = fopen(argv[2], "rb");
    if (!back_fp){
        printf("Couldn't open backing store file: %s\n", argv[2]);
        return 1;
    }
    addr_fp = fopen(argv[3], "r");
    if (!addr_fp){
        printf("Couldn't open address file: %s\n", argv[3]);
        fclose(back_fp);
        return 1;
    }
    out_fp = fopen(out_name, "w");
    if (!out_fp){
        printf("Couldn't create the output file\n");
        fclose(back_fp);
        fclose(addr_fp);
        return 1;
    }
    init_state();

    while (fscanf(addr_fp, "%d", &logical) == 1){
        int phys = resolve(logical, back_fp, &value);
        if (phys < 0){
            fclose(back_fp);
            fclose(addr_fp);
            fclose(out_fp);
            return 1;
        }
        fprintf(out_fp, "%d,%d,%d\n", logical, phys, value);
    }
    if (addr_count > 0){
        pf_rate = (double)fault_count / addr_count * 100.0;
        hit_rate = (double)hit_count / addr_count * 100.0;
    } else{
        pf_rate = 0.0;
        hit_rate = 0.0;
    }

    fprintf(out_fp, "Page Faults Rate,%.2f%%,\n", pf_rate);
    fprintf(out_fp, "TLB Hits Rate,%.2f%%,\n", hit_rate);
    fclose(back_fp);
    fclose(addr_fp);
    fclose(out_fp);

    return 0;
}