/* SPDX-License-Identifier: Apache-2.0 */
#define main existing_dfu_harness_main
#include "test_v4.c"
#undef main

static void fresh_application(void) {
    memset(memory,255,sizeof(memory));
    memcpy(memory,"\x00\x04\x04\x00\x00\x00\x00\x00",8);
    memcpy(memory+APP_ADDRESS*2,"\x0f\x3d\x24\x00",4);
    manifested=dfu_restart=application_invalidated=0;supported=1;broken=0;configure();
}

static void accepted_detach(uint16_t timeout) {
    unsigned int before=erases+writes;
    setup_request(0x21,0,timeout,0,0);
    CHECK(phase==STATUS_IN && usb_bdt[1].BDCNT==0);
    CHECK(state==DFU_IDLE || state==DFU_UPLOAD);
    CHECK(!status && !dfu_restart);
    dfu_poll();CHECK(!dfu_restart && erases+writes==before);
    in_done();CHECK(usb_control_idle() && dfu_restart);
    CHECK(erases+writes==before);
}

static void test_fresh_entry_detach(void) {
    unsigned int i;
    const uint16_t timeouts[]={0,1000,65535};
    for(i=0;i<sizeof(timeouts)/sizeof(timeouts[0]);++i) {
        fresh_application();
        dfu_bus_reset();configure();CHECK(!dfu_restart && !manifested);
        accepted_detach(timeouts[i]);
        dfu_bus_reset();CHECK(dfu_restart);
    }
    fresh_application();
    memory[APP_ADDRESS*2]=memory[APP_ADDRESS*2+1]=255;
    memory[APP_ADDRESS*2+2]=0;
    accepted_detach(1000); /* Match the startup guard's complete 24-bit check. */
}

static void test_upload_then_detach(void) {
    unsigned int i;
    fresh_application();
    setup_request(0xA1,2,0,0,256);finish();CHECK(state==DFU_UPLOAD);
    accepted_detach(1000);
    fresh_application();
    for(i=0;i<=IMAGE_ROWS;++i) {
        setup_request(0xA1,2,i,0,256);CHECK(phase!=STALLED);finish();
    }
    CHECK(state==DFU_IDLE && !manifested);
    accepted_detach(1000);
}

static void test_cancel_before_status_ack(void) {
    unsigned int i,before=erases+writes;
    for(i=0;i<5;++i) {
        fresh_application();setup_request(0x21,0,1000,0,0);
        CHECK(phase==STATUS_IN && !dfu_restart);
        if(i==0) { setup_request(0xA1,5,0,0,1);finish(); }
        if(i==1) { setup_request(0,9,0,0,0);finish(); }
        if(i==2) { setup_request(1,11,0,0,0);finish(); }
        if(i==3) { dfu_bus_reset();configure(); }
        if(i==4) {
            out_packet(0,0);CHECK(phase==STALLED);
            setup_request(1,11,0,0,0);finish();
        }
        dfu_poll();CHECK(!dfu_restart && erases+writes==before);
    }
    fresh_application();setup_request(0x21,0,1000,0,0);
    for(i=0;i<30;++i) { TMR1=(TMR1+50000)&65535;usb_handler();dfu_poll(); }
    CHECK(!dfu_restart);in_done();CHECK(dfu_restart);
}

static void test_reject_unsafe_detach(void) {
    unsigned int i,before=erases+writes;
    const uint8_t unsafe[]={DFU_SYNC,DFU_BUSY,DFU_DOWNLOAD,DFU_MSYNC,DFU_MANIFEST,DFU_ERROR};
    for(i=0;i<sizeof(unsafe);++i) {
        fresh_application();state=unsafe[i];job=job_ready=1;
        setup_request(0x21,0,1000,0,0);CHECK(phase==STALLED);
        dfu_poll();CHECK(!dfu_restart && !job && erases+writes==before);
    }
    for(i=0;i<4;++i) {
        fresh_application();
        if(i==0)setup_request(0xA1,0,1000,0,0);
        if(i==1)setup_request(0x21,0,1000,1,0);
        if(i==2)setup_request(0x21,0,1000,0,1);
        if(i==3) { reset();setup_request(0x21,0,1000,0,0); }
        CHECK(phase==STALLED && !dfu_restart && erases+writes==before);
    }
    fresh_application();memset(memory+APP_ADDRESS*2,255,3);
    setup_request(0x21,0,1000,0,0);
    CHECK(phase==STALLED && status==9 && !dfu_restart && erases+writes==before);
    fresh_application();setup_request(0x21,1,0,0,256);
    out_packet((const uint8_t *)"BP4D",4);
    CHECK(phase==STALLED);clear_error();
    setup_request(0x21,1,0,0,256);
    setup_request(0x21,0,1000,0,0);
    CHECK(phase==STALLED && !dfu_restart && erases+writes==before);
}

static void test_failed_manifest_cannot_detach(void) {
    static uint8_t rows[65][256],header[256];unsigned int i,before;
    fresh_application();corpus(rows,header);header[8]^=1;
    block_data(0,header);
    for(i=1;i<=65;++i)block_data(i,rows[i-1]);
    setup_request(0x21,1,66,0,0);CHECK(state==DFU_ERROR);
    clear_error();before=erases+writes;
    setup_request(0x21,0,1000,0,0);dfu_poll();
    CHECK(phase==STALLED && status==9 && !dfu_restart);
    CHECK(memory[APP_ADDRESS*2]==255 && erases+writes==before);
}

static void test_manifest_then_detach(void) {
    static uint8_t rows[65][256],header[256];unsigned int i;
    fresh_application();corpus(rows,header);block_data(0,header);
    for(i=1;i<=65;++i)block_data(i,rows[i-1]);
    manifest(65);CHECK(manifested && !dfu_restart);
    accepted_detach(1000);
}

static void test_failed_entry_commit_cannot_detach(void) {
    static uint8_t rows[65][256],header[256];unsigned int i,before;
    fresh_application();corpus(rows,header);block_data(0,header);
    for(i=1;i<=65;++i)block_data(i,rows[i-1]);
    setup_request(0x21,1,66,0,0);in_done();broken=1;
    setup_request(0xA1,3,0,0,6);finish();dfu_poll();
    CHECK(state==DFU_ERROR && status==7 && memory[APP_ADDRESS*2]==0);
    broken=0;clear_error();before=erases+writes;
    setup_request(0x21,6,0,0,0);finish();dfu_bus_reset();configure();
    setup_request(0x21,0,1000,0,0);
    CHECK(phase==STALLED && status==9 && !dfu_restart && erases+writes==before);
    clear_error();block_data(0,header);
    for(i=1;i<=65;++i)block_data(i,rows[i-1]);
    manifest(65);accepted_detach(1000);
}

int main(void) {
    test_fresh_entry_detach();
    test_upload_then_detach();
    test_cancel_before_status_ack();
    test_reject_unsafe_detach();
    test_failed_manifest_cannot_detach();
    test_manifest_then_detach();
    test_failed_entry_commit_cannot_detach();
    CHECK(functional[2]==0x0F && dfu_config_descriptor[20]==functional[2]);
    printf("production EP0/DFU DETACH: %u checks passed\n",checks);
    return 0;
}
