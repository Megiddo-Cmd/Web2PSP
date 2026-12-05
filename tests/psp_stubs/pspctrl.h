#ifndef TEST_PSPCTRL_H
#define TEST_PSPCTRL_H
#include <stdint.h>
typedef struct { uint32_t Buttons; unsigned char Lx,Ly; } SceCtrlData;
#define PSP_CTRL_START (1u<<0)
#define PSP_CTRL_SELECT (1u<<1)
#define PSP_CTRL_CROSS (1u<<2)
#define PSP_CTRL_CIRCLE (1u<<3)
#define PSP_CTRL_UP (1u<<4)
#define PSP_CTRL_RIGHT (1u<<5)
#define PSP_CTRL_DOWN (1u<<6)
#define PSP_CTRL_LEFT (1u<<7)
#define PSP_CTRL_LTRIGGER (1u<<8)
#define PSP_CTRL_RTRIGGER (1u<<9)
#define PSP_CTRL_TRIANGLE (1u<<10)
#define PSP_CTRL_SQUARE (1u<<11)
#define PSP_CTRL_MODE_ANALOG 1
int sceCtrlSetSamplingCycle(int cycle);
int sceCtrlSetSamplingMode(int mode);
int sceCtrlReadBufferPositive(SceCtrlData *pad,int count);
#endif
