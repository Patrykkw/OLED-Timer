#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "pico/stdlib.h"
#include "pico/sync.h"
#include "hardware/timer.h"
#include "hardware/i2c.h"

#include "pico/multicore.h"
#include "oled_font.h"

// I2C defines
// This example will use I2C1 on GPIO26 (SDA) and GPIO27 (SCL) running at 400KHz.
// Pins can be changed, see the GPIO function select table in the datasheet for information on GPIO assignments
#define I2C_PORT i2c1
#define I2C_SDA 26
#define I2C_SCL 27

#define OLED_ADDR 0x3C

//Global variables
uint8_t OLEDpage = 0;

static repeating_timer_t t10ms;
static volatile uint8_t CoreT = 0;

static volatile uint32_t TotalElaspedtime = 0;

uint8_t time[4] = {0, 0, 0, 0};


static bool everyCentiSec(repeating_timer_t *rt){
    (void)rt;
    TotalElaspedtime++;
    return true;
}


static void OLEDcmd(uint8_t c) {
    uint8_t buf[2] = {0x00, c};
    i2c_write_blocking(I2C_PORT, OLED_ADDR, buf, 2, false);
}

static void OLEDdataBlocks16(const uint8_t *data, size_t len) {
    uint8_t buf[17];
    buf[0] = 0x40;

    size_t blocks = len >> 4;

    while (blocks--) {
        uint8_t *payload = buf + 1;
        uint8_t i = 4; 
        while (i--) {  
            *payload++ = *data++;
            *payload++ = *data++;
            *payload++ = *data++;
            *payload++ = *data++;
        }
        i2c_write_blocking(I2C_PORT, OLED_ADDR, buf, 17, false);
    }

    size_t rem = len & 0xF;
    if (!rem) return;

    uint8_t *payload = buf + 1;
    blocks = rem;
    while (blocks--) {   
        *payload++ = *data++;
    }
    i2c_write_blocking(I2C_PORT, OLED_ADDR, buf, rem + 1, false); 
}


static void OLEDset_pos(uint8_t page, uint8_t col) {
    OLEDcmd(0xB0 | (page & 0x07));                 // page 0..7
    OLEDcmd(0x00 | (col & 0x0F));                  // lower col nibble
    OLEDcmd(0x10 | ((col >> 4) & 0x0F));           // upper col nibble
}

static void oled_init_ssd1306(void) {
    sleep_ms(50);

    OLEDcmd(0xAE); // display off
    OLEDcmd(0xD5); OLEDcmd(0x80); // clock divide
    OLEDcmd(0xA8); OLEDcmd(0x3F); // multiplex 1/64
    OLEDcmd(0xD3); OLEDcmd(0x00); // display offset
    OLEDcmd(0x40);                 // start line = 0
    OLEDcmd(0x8D); OLEDcmd(0x14); // charge pump ON
    OLEDcmd(0x20); OLEDcmd(0x00); // memory mode = horizontal
    OLEDcmd(0xA1);                 // segment remap (mirror X)
    OLEDcmd(0xC8);                 // COM scan dec (mirror Y)
    OLEDcmd(0xDA); OLEDcmd(0x12); // COM pins for 128x64
    OLEDcmd(0x81); OLEDcmd(0x7F); // contrast
    OLEDcmd(0xD9); OLEDcmd(0xF1); // precharge
    OLEDcmd(0xDB); OLEDcmd(0x40); // vcomh
    OLEDcmd(0xA4);                 // display follows RAM
    OLEDcmd(0xA6);                 // normal (not inverted)
    //OLEDcmd(0xAF);                 // display ON
}

static void OLEDclearPage(uint8_t page, size_t len){
    uint8_t zeros[128];
    memset(zeros, 0, sizeof(zeros));

    OLEDset_pos(page, 0);
    OLEDdataBlocks16(zeros, len);
}

static void OLEDclear(void) {
    uint8_t zeros[128];
    memset(zeros, 0, sizeof(zeros));
    for (uint8_t page = 0; page < 8; page++) {
        OLEDset_pos(page, 0);
        OLEDdataBlocks16(zeros, 128);
    }
}

static void OLEDwriteChar(uint8_t col, char c){
    const uint8_t *character = char6x8(c);

    OLEDset_pos(OLEDpage, col);
    OLEDdataBlocks16(character, 6);
}

void OLEDwrite2DigitAt(uint8_t col, uint8_t value) {
    char tens = (value / 10) + '0';
    char ones = (value % 10) + '0';

    OLEDwriteChar(col, tens);
    OLEDwriteChar(col + 6, ones);
}

void OLEDdrawTimer(uint8_t col) {

    // HH
    OLEDwrite2DigitAt(col, time[3]);
    OLEDwriteChar(col + 12, ':');
    // MM
    OLEDwrite2DigitAt(col + 18, time[2]);
    OLEDwriteChar(col + 30, ':');
    // SS
    OLEDwrite2DigitAt(col + 36, time[1]);
    OLEDwriteChar(col + 48, ':');
    // CS
    OLEDwrite2DigitAt(col + 54, time[0]);

}




//Core 1
void core1Start(){

    // I2C Initialisation. Using it at 400Khz.
    i2c_init(I2C_PORT, 400*1000);
    
    gpio_set_function(I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL, GPIO_FUNC_I2C);

    gpio_pull_up(I2C_SDA);
    gpio_pull_up(I2C_SCL);
    // For more examples of I2C use see https://github.com/raspberrypi/pico-examples/tree/master/i2c

    sleep_ms(200);
    oled_init_ssd1306();
    sleep_ms(500);
    OLEDclear();
    sleep_ms(500);
    OLEDcmd(0xAF); //display ON

    OLEDpage = 0;
    OLEDwriteChar(6 , 'T');
    OLEDwriteChar(12, 'I');
    OLEDwriteChar(18, 'M');
    OLEDwriteChar(24, 'E');
    OLEDwriteChar(30, 'R');

    OLEDpage = 3;
    printf("Czesc, rdzeniu1!\n");
    while(true){

        if(__atomic_load_n(&CoreT, __ATOMIC_ACQUIRE)){
            OLEDdrawTimer(0);
            //Update CoreT once Core0 can resume time updated
            __atomic_store_n(&CoreT, 0, __ATOMIC_RELEASE);
            __sev();
        }
        else{
            __wfe();
        }
        
    }
}


// Core 0
int main() {
    stdio_init_all();
    sleep_ms(50);

    add_repeating_timer_ms(10, everyCentiSec, NULL, &t10ms);

    multicore_launch_core1(core1Start);

    while (true) {

        if(!__atomic_load_n(&CoreT, __ATOMIC_ACQUIRE)){
            uint32_t irq = save_and_disable_interrupts();
            uint32_t cs = TotalElaspedtime;
            restore_interrupts(irq);

            cs %= (100u * 60u * 60u * 100u);

            uint32_t hh = cs / (60u * 60u * 100u);
            cs %= (60u * 60u * 100u);

            uint32_t mm = cs / (60u * 100u);
            cs %= (60u * 100u);

            uint32_t ss = cs / 100u;
            uint32_t cc = cs % 100u;

            time[0] = (uint8_t)cc;
            time[1] = (uint8_t)ss;
            time[2] = (uint8_t)mm;
            time[3] = (uint8_t)hh;

            __atomic_store_n(&CoreT, 1, __ATOMIC_RELEASE);
            __sev();
        }
        sleep_ms(40);
    }
    return 0;
}
