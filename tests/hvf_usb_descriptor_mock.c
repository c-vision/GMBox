/* Validate the actual descriptors and GET_DESCRIPTOR path, no real HV APIs. */
#define main hvf_production_main
#include "../tools/hvf_win.c"
#undef main
#include <assert.h>
int main(void)
{
    struct usb_dev d={.is_kbd=1,.is_composite=1};
    uint8_t dd_request[8]={0x80,6,0,1,0,0,18,0};
    assert(usb_setup(&d,dd_request)==0 && d.ctl_len==18);
    assert(d.ctl_buf[10]==4); /* distinct identity from the historical keyboard-only device */
    uint8_t c[256];
    int n=usb_config_desc(&d,c);
    assert(n==59 && (c[2]|(c[3]<<8))==n && c[4]==2);
    int interfaces=0, iface=-1;
    unsigned advertised[2]={0};
    for(int off=0;off<n;) {
        assert(c[off]>=2 && off+c[off]<=n);
        if(c[off+1]==4) {iface=c[off+2];assert(iface==interfaces);interfaces++;}
        if(c[off+1]==0x21) {assert(iface>=0 && iface<2);advertised[iface]=c[off+7]|(c[off+8]<<8);}
        off+=c[off];
    }
    assert(interfaces==c[4]);
    assert(c[40]==0 && c[41]==0); /* absolute pointer: non-boot HID */
    assert(c[56]==HVF_POINTER_REPORT_SIZE);

    for(int i=0;i<2;i++) {
        uint8_t setup[8]={0x81,6,0,0x22,(uint8_t)i,0,(uint8_t)advertised[i],0};
        assert(usb_setup(&d,setup)==0);
        assert(d.ctl_len==(int)advertised[i]);
        assert(advertised[i]==(i?sizeof mouse_report_desc:sizeof kbd_report_desc));
        /* Parse HID short items and require properly closed collections. */
        int depth=0;
        for(unsigned off=0;off<advertised[i];) {
            unsigned tag=d.ctl_buf[off++],len=tag&3; if(len==3)len=4;
            assert(tag!=0xfe && off+len<=advertised[i]);
            if((tag&0xfc)==0xa0)depth++;
            if((tag&0xfc)==0xc0){assert(depth>0);depth--;}
            off+=len;
        }
        assert(depth==0);
    }
    /* Decode actual HID input items: buttons/padding 8 bits, absolute X/Y
     * 32 bits, relative wheel 8 bits. A closed collection alone is not enough. */
    unsigned size=0,count=0,page=0,usage[8]={0},nu=0,totalbits=0;
    int absolute_axes=0,relative_wheel=0;
    for(unsigned off=0;off<sizeof mouse_report_desc;) {
        unsigned tag=mouse_report_desc[off++],len=tag&3,v=0;if(len==3)len=4;
        for(unsigned i=0;i<len;i++)v|=(unsigned)mouse_report_desc[off++]<<(8*i);
        if(tag==0x75)size=v;if(tag==0x95)count=v;if(tag==0x05)page=v;
        if(tag==0x09 && nu<8)usage[nu++]=v;
        if((tag&0xfc)==0x80) {
            totalbits+=size*count;
            if(page==1 && size==16 && count==2) {
                assert(nu==2 && usage[0]==0x30 && usage[1]==0x31 && v==2);
                absolute_axes++;
            }
            if(page==1 && size==8 && count==1 && nu==1 && usage[0]==0x38) {
                assert(v==6);relative_wheel++;
            }
        }
        if((tag&0x0c)==0)nu=0; /* local usages reset after every main item */
    }
    assert(absolute_axes==1 && relative_wheel==1 && totalbits==8*HVF_POINTER_REPORT_SIZE);
    for(int i=0;i<8;i++)assert(hvf_pointer_capture(i&1,i&2,i&4)==(i==7));
    uint16_t x,y;

    hvf_pointer_map(0,599,800,600,&x,&y);assert(x==0 && y==0);
    hvf_pointer_map(799,0,800,600,&x,&y);assert(x==32767 && y==32767);
    hvf_pointer_map(399.5,299.5,800,600,&x,&y);assert(x==16384 && y==16384);
    hvf_pointer_map(799,599,1600,1200,&x,&y);assert(x>16300 && x<16400 && y>16300 && y<16500);
    hvf_pointer_map(-20,900,800,600,&x,&y);assert(x==0 && y==0);
    hvf_pointer_map(900,-20,800,600,&x,&y);assert(x==32767 && y==32767);
    /* FIFO parser: motion, click/drag and wheel retain exact absolute X/Y. */
    char point[]="point 12345 23456";usb_cmd_line(point);
    uint8_t *r=usb_devs[0].mq[0];
    assert(r[0]==0 && (r[1]|(r[2]<<8))==12345 && (r[3]|(r[4]<<8))==23456);
    char down[]="down l";usb_cmd_line(down);assert(usb_devs[0].mq[1][0]==1);
    char move[]="point 32767 0";usb_cmd_line(move);r=usb_devs[0].mq[2];
    assert(r[0]==1 && r[1]==255 && r[2]==127 && r[3]==0 && r[4]==0);
    char up[]="up l";usb_cmd_line(up);assert(usb_devs[0].mq[3][0]==0);
    char wheel[]="wheel -1";usb_cmd_line(wheel);r=usb_devs[0].mq[4];
    assert(r[0]==0 && r[1]==255 && r[2]==127 && r[5]==255);
    int tail=usb_devs[0].mqt;
    for(int i=0;i<1000;i++){char p[64];snprintf(p,sizeof p,"point %d %d",i,2*i);usb_cmd_line(p);}
    assert(usb_devs[0].mqt==tail+1);
    uint8_t *latest=usb_devs[0].mq[tail];
    assert((latest[1]|(latest[2]<<8))==999 && (latest[3]|(latest[4]<<8))==1998);
    char down2[]="down l";usb_cmd_line(down2);
    char p2[]="point 1000 2000";usb_cmd_line(p2);
    char up2[]="up l";usb_cmd_line(up2);
    assert(usb_devs[0].mqt==tail+4 && usb_devs[0].mq[tail+1][0]==1 && usb_devs[0].mq[tail+3][0]==0);
    setenv("GMBOX_FB_INTERVAL_MS","33",1);assert(fb_interval_us()==33000);
    setenv("GMBOX_FB_INTERVAL_MS","0",1);assert(fb_interval_us()==10000000);
    unsetenv("GMBOX_FB_INTERVAL_MS");
    /* Real EHCI interrupt-IN path copies all six bytes into a tiny mock RAM. */
    uint32_t ramwords[2048]={0};uint8_t *ram=(uint8_t*)ramwords;g_ram=ram;
    usb_portsc[0]=4;usb_devs[0].addr=1;usb_devs[0].is_composite=1;usb_devs[0].mqh=4;usb_devs[0].mqt=5;
    uint32_t *qh=(uint32_t*)ram;
    qh[1]=1|(2<<8);qh[3]=RAM_IPA+128;qh[4]=1;qh[5]=1;
    qh[6]=0x80|(1<<8)|(HVF_POINTER_REPORT_SIZE<<16);qh[7]=RAM_IPA+4096;
    usb_qh(RAM_IPA,1);
    assert(!memcmp(ram+4096,r,HVF_POINTER_REPORT_SIZE));
    assert(!(qh[6]&0x80) && usb_devs[0].mqh==5);g_ram=NULL;
    puts("PASS: absolute HID axes, Retina mapping, button/wheel coordinates and six-byte EHCI transfer");
    return 0;
}
