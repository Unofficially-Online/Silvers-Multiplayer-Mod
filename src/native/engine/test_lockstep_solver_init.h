/* Solver init (lockstep_solver_init.h). Synthetic: the stub fills the whole solver with zeros before the constructor
 * runs, passes the arguments through and returns its result; the site states and the original-byte view. Native image
 * (X4.exe mapped, its constructor run): the pins hold, the constructor leaves 24,126 of the 102,240 bytes as they were,
 * and through the stub none of them keeps the old fill, on the Agent's path and the controller's alike. */
static unsigned char *tsi_seen;static void *tsi_args[3];static unsigned tsi_calls,tsi_dirty;
static void *tsi_original(void *self,void *a,void *b,void *c) {
    ++tsi_calls;tsi_seen=self;tsi_args[0]=a;tsi_args[1]=b;tsi_args[2]=c;tsi_dirty=0;
    if(!self) return (void *)8;
    for(size_t i=0;i<SINIT_BYTES;i++) tsi_dirty+=((unsigned char *)self)[i]!=0;
    ((unsigned char *)self)[0]=0x11;return (unsigned char *)self+8;
}
static void test_solver_init(void) {
    unsigned char *block=VirtualAlloc(NULL,SINIT_BYTES+0x1000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);assert(block);
    memset(block,0xab,SINIT_BYTES+0x1000);
    sinit_original=tsi_original;sinit_agents=sinit_controllers=0;tsi_calls=0;
    void *r=sinit_agent(block,(void *)1,(void *)2,(void *)3);
    assert(tsi_calls==1 && tsi_seen==block && !tsi_dirty && r==block+8 && block[0]==0x11);
    assert(tsi_args[0]==(void *)1 && tsi_args[1]==(void *)2 && tsi_args[2]==(void *)3);
    assert(block[SINIT_BYTES]==0xab && block[SINIT_BYTES+0xfff]==0xab);   /* the fill ends with the solver */
    assert(sinit_agents==1 && !sinit_controllers);
    memset(block,0xcd,SINIT_BYTES);r=sinit_controller(block,NULL,NULL,NULL);
    assert(tsi_calls==2 && !tsi_dirty && r==block+8 && sinit_agents==1 && sinit_controllers==1);
    assert(sinit_controller(NULL,NULL,NULL,NULL)==(void *)8 && tsi_calls==3 && sinit_controllers==1);   /* no block: no fill */
    sinit_original=NULL;
    /* the site states over a synthetic image: the original call, ours, something else */
    unsigned char *fake=VirtualAlloc(NULL,0xea0000u,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);assert(fake);
    unsigned char *saved_image=image;image=fake;sinit_test_image=fake;
    for(unsigned i=0;i<SINIT_SITES;i++) {
        const int32_t d=(int32_t)(SINIT_CTOR-(sinit_sites[i].site+5u));fake[sinit_sites[i].site]=0xe8;memcpy(fake+sinit_sites[i].site+1,&d,4);
        assert(sinit_call_state(i)==0);
    }
    unsigned char *page=sinit_page;sinit_page=fake+0x100000u;
    {const int32_t d=sinit_rel(1,sinit_stub(1));memcpy(fake+sinit_sites[1].site+1,&d,4);}
    assert(sinit_call_state(1)==1 && sinit_call_state(0)==0);
    {const int32_t d=sinit_rel(2,sinit_stub(0));memcpy(fake+sinit_sites[2].site+1,&d,4);}   /* the Agent's stub at a controller's site */
    assert(sinit_call_state(2)==-1);
    fake[sinit_sites[3].site]=0xe9;assert(sinit_call_state(3)==-1);
    /* the view other modules read: the original rel32 wherever a site is ours */
    sinit_installed[1]=1;
    unsigned char copy[16];memcpy(copy,fake+sinit_sites[1].site-3,16);
    assert(sinit_overlaps(fake+sinit_sites[1].site-3,16) && !sinit_overlaps(fake+sinit_sites[1].site+5,8) && !sinit_overlaps(fake+sinit_sites[0].site,5));
    sinit_unpatch_copy(fake+sinit_sites[1].site-3,copy,16);
    {int32_t d;memcpy(&d,copy+4,4);assert(copy[3]==0xe8 && d==(int32_t)(SINIT_CTOR-(sinit_sites[1].site+5u)));}
    sinit_installed[1]=0;sinit_page=page;image=saved_image;sinit_test_image=NULL;
    VirtualFree(fake,0,MEM_RELEASE);VirtualFree(block,0,MEM_RELEASE);
    printf("solver init: the stub zero-fills the 0x18f60-byte solver before the constructor, arguments and result passed through; site states and the original-byte view verified\n");
}
static void test_solver_init_native_image(const char *path) {
    FILE *file=fopen(path,"rb");assert(file);IMAGE_DOS_HEADER dos;IMAGE_NT_HEADERS64 nt;
    assert(fread(&dos,1,sizeof(dos),file)==sizeof(dos) && dos.e_magic==IMAGE_DOS_SIGNATURE && dos.e_lfanew>0 && dos.e_lfanew<4096);
    assert(!fseek(file,dos.e_lfanew,SEEK_SET) && fread(&nt,1,sizeof(nt),file)==sizeof(nt) && nt.OptionalHeader.SizeOfImage==0x6fa9000);
    unsigned char *prior=image;image=VirtualAlloc(NULL,nt.OptionalHeader.SizeOfImage,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);assert(image);
    for(unsigned i=0;i<nt.FileHeader.NumberOfSections;i++) {
        IMAGE_SECTION_HEADER section;assert(fread(&section,1,sizeof(section),file)==sizeof(section));long next=ftell(file);
        if(section.SizeOfRawData) {
            assert(!fseek(file,section.PointerToRawData,SEEK_SET));
            assert(fread(image+section.VirtualAddress,1,section.SizeOfRawData,file)==section.SizeOfRawData);
        }
        assert(!fseek(file,next,SEEK_SET));
    }
    fclose(file);
    for(unsigned i=0;i<SINIT_SITES;i++) assert(sinit_call_state(i)==0);
    assert(sinit_pins_ok());
    /* The constructor as shipped, over two fills: the bytes it never writes keep each fill. */
    DWORD old;assert(VirtualProtect(image,nt.OptionalHeader.SizeOfImage,PAGE_EXECUTE_READWRITE,&old));
    /* The vector constructor iterator 0x174f6dc calls each element's constructor through the CFG dispatch pointer
     * 0x1bc2480 (the file holds its default, a jmp rax in the image, at the preferred base): relocated to this mapping. */
    {uint64_t v;memcpy(&v,image+0x1bc2480u,8);const uint64_t base=nt.OptionalHeader.ImageBase;
     assert(v>=base && v<base+nt.OptionalHeader.SizeOfImage);v=(uint64_t)(uintptr_t)image+(v-base);memcpy(image+0x1bc2480u,&v,8);}
    unsigned char *a=VirtualAlloc(NULL,SINIT_BYTES,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE),*b=VirtualAlloc(NULL,SINIT_BYTES,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    assert(a && b);
    sinit_ctor_fn ctor=(sinit_ctor_fn)(void *)(image+SINIT_CTOR);
    memset(a,0xab,SINIT_BYTES);memset(b,0x5c,SINIT_BYTES);ctor(a,NULL,NULL,NULL);ctor(b,NULL,NULL,NULL);
    size_t unset=0;for(size_t i=0;i<SINIT_BYTES;i++) unset+=a[i]==0xab && b[i]==0x5c;
    assert(unset==24126u);   /* 102,240 - 78,114 (lockstep_join_world.h's SOLVER note) */
    /* Through the stub (the Agent's and the controller's): no old fill left, and the same bytes from either fill but the
     * pointers into the object itself, which follow its address. */
    sinit_original=NULL;
    memset(a,0xab,SINIT_BYTES);memset(b,0x5c,SINIT_BYTES);sinit_agent(a,NULL,NULL,NULL);sinit_controller(b,NULL,NULL,NULL);
    size_t differ=0;
    for(size_t i=0;i+8<=SINIT_BYTES;i+=8) {
        uint64_t x,y;memcpy(&x,a+i,8);memcpy(&y,b+i,8);
        if(x!=y && !(x-(uintptr_t)a==y-(uintptr_t)b && x>=(uintptr_t)a && x<(uintptr_t)a+SINIT_BYTES)) ++differ;
    }
    assert(!differ);
    /* The stub's pins over the patched sites: the windows still match (the original rel32 restored in the copy). */
    unsigned char *page=sinit_page;sinit_page=sinit_alloc_near();assert(sinit_page);
    for(unsigned i=0;i<SINIT_SITES;i++) {const int32_t d=sinit_rel(i,sinit_stub(i));memcpy(image+sinit_sites[i].site+1,&d,4);assert(sinit_call_state(i)==1);}
    assert(sinit_pins_ok());
    VirtualFree(sinit_page,0,MEM_RELEASE);sinit_page=page;
    VirtualFree(a,0,MEM_RELEASE);VirtualFree(b,0,MEM_RELEASE);
    VirtualFree(image,0,MEM_RELEASE);image=prior;
    printf("pinned native image solver init: pins hold; X4's constructor leaves %zu of 0x18f60 bytes unset; through the stub the Agent's and the controller's solver are byte-equal from two fills\n",unset);
}
