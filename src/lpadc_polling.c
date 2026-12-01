/* ParkSense: integracion FRDM-MCXA156. Base adaptada del segundo parcial. */
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "board.h"
#include "app.h"
#include "pin_mux.h"
#include "fsl_common.h"
#include "fsl_clock.h"
#include "fsl_reset.h"
#include "fsl_gpio.h"
#include "fsl_ctimer.h"
#include "fsl_inputmux.h"
#include "fsl_lpadc.h"
#include "fsl_lpuart.h"
#include "fsl_dac.h"
#include "park_logic.h"
#include "park_i2c.h"
#define TRIG 1U
#define BUZZ 31U
#define BUTTON 7U
static volatile uint32_t ms, rise, pulse;
static volatile uint8_t echo_state; /* 0 idle, 1 rise, 2 fall, 3 complete */
static volatile bool button_edge;
static uint32_t mm, ping_at, adc_sum;
static unsigned threshold=30U, adc_n, failures, manual_duty=25U, pwm_last=101U;
static bool valid, alarm, paused, manual, adc_pending, fault;
static volatile uint16_t rh,rt,th,tt;
static volatile bool overflow;
static uint8_t rx[256],tx[512];
static void tick(uint32_t flags){(void)flags;++ms;}
static ctimer_callback_t tick_cb=tick;
static void echo_cb(uint32_t flags){
    (void)flags;uint32_t t=CTIMER_GetCaptureValue(CTIMER0,kCTIMER_Capture_0);
    if(echo_state==1U){rise=t;echo_state=2U;CTIMER_EnableRisingEdgeCapture(CTIMER0,kCTIMER_Capture_0,false);CTIMER_EnableFallingEdgeCapture(CTIMER0,kCTIMER_Capture_0,true);}
    else if(echo_state==2U){pulse=t-rise;echo_state=3U;CTIMER_EnableFallingEdgeCapture(CTIMER0,kCTIMER_Capture_0,false);}
}
static ctimer_callback_t capture_cb=echo_cb;
void GPIO1_IRQHandler(void){uint32_t flags=GPIO_GpioGetInterruptFlags(GPIO1);GPIO_GpioClearInterruptFlags(GPIO1,flags);if(flags&(1UL<<BUTTON))button_edge=true;SDK_ISR_EXIT_BARRIER;}
static void timers_init(void){
    ctimer_config_t c;ctimer_match_config_t match={0};
    CLOCK_AttachClk(kFRO_HF_to_CTIMER2);CLOCK_SetClockDiv(kCLOCK_DivCTIMER2,1U);RESET_ReleasePeripheralReset(kCTIMER2_RST_SHIFT_RSTn);
    CTIMER_GetDefaultConfig(&c);CTIMER_Init(CTIMER2,&c);
    match.matchValue=CLOCK_GetCTimerClkFreq(2U)/1000U;match.enableCounterReset=true;match.enableInterrupt=true;
    CTIMER_RegisterCallBack(CTIMER2,&tick_cb,kCTIMER_SingleCallback);CTIMER_SetupMatch(CTIMER2,kCTIMER_Match_0,&match);EnableIRQ(CTIMER2_IRQn);CTIMER_StartTimer(CTIMER2);
    CLOCK_AttachClk(kFRO_HF_to_CTIMER0);CLOCK_SetClockDiv(kCLOCK_DivCTIMER0,1U);RESET_ReleasePeripheralReset(kCTIMER0_RST_SHIFT_RSTn);
    CLOCK_EnableClock(kCLOCK_GateINPUTMUX0);RESET_ReleasePeripheralReset(kINPUTMUX0_RST_SHIFT_RSTn);
    INPUTMUX_AttachSignal(INPUTMUX0,0U,kINPUTMUX_CtimerInp12ToTimer0Captsel);
    CTIMER_GetDefaultConfig(&c);c.prescale=CLOCK_GetCTimerClkFreq(0U)/1000000U-1U;CTIMER_Init(CTIMER0,&c);
    CTIMER_RegisterCallBack(CTIMER0,&capture_cb,kCTIMER_SingleCallback);EnableIRQ(CTIMER0_IRQn);CTIMER_StartTimer(CTIMER0);
    CLOCK_AttachClk(kFRO_HF_to_CTIMER1);CLOCK_SetClockDiv(kCLOCK_DivCTIMER1,1U);RESET_ReleasePeripheralReset(kCTIMER1_RST_SHIFT_RSTn);
    CTIMER_GetDefaultConfig(&c);CTIMER_Init(CTIMER1,&c);
    (void)CTIMER_SetupPwm(CTIMER1,kCTIMER_Match_3,kCTIMER_Match_2,25U,1000U,CLOCK_GetCTimerClkFreq(1U),false);CTIMER_StartTimer(CTIMER1);
}
static void pwm_set(unsigned d){if(d==pwm_last)return;pwm_last=d;
    if(d==0U||d==100U){GPIO_PinWrite(GPIO3,12U,d==100U);Park_PwmMux(0);}
    else{(void)CTIMER_UpdatePwmDutycycle(CTIMER1,kCTIMER_Match_3,kCTIMER_Match_2,(uint8_t)d);Park_PwmMux(1);}}
static void dac_init(void){dac_config_t c;CLOCK_AttachClk(kFRO12M_to_DAC0);CLOCK_SetClockDiv(kCLOCK_DivDAC0,1U);RESET_ReleasePeripheralReset(kDAC0_RST_SHIFT_RSTn);SPC0->ACTIVE_CFG1 |= 0x10U;DAC_GetDefaultConfig(&c);c.referenceVoltageSource=kDAC_ReferenceVoltageSourceAlt1;DAC_Init(DAC0,&c);DAC_Enable(DAC0,true);DAC_SetData(DAC0,0U);}
static void adc_init(void){lpadc_config_t c;lpadc_conv_command_config_t cmd;lpadc_conv_trigger_config_t trig;LPADC_GetDefaultConfig(&c);
#if defined(FSL_FEATURE_LPADC_HAS_CFG_PWRSEL) && FSL_FEATURE_LPADC_HAS_CFG_PWRSEL
    c.powerLevelMode=kLPADC_PowerLevelAlt4;
#endif
    c.enableAnalogPreliminary=true;
#if !(defined(FSL_FEATURE_LPADC_HAS_CFG_REFSEL) && (FSL_FEATURE_LPADC_HAS_CFG_REFSEL==0U))
    c.referenceVoltageSource=kLPADC_ReferenceVoltageAlt3;
#endif
    LPADC_Init(ADC1,&c);
#if defined(FSL_FEATURE_LPADC_HAS_CTRL_CALOFS) && FSL_FEATURE_LPADC_HAS_CTRL_CALOFS
    LPADC_DoOffsetCalibration(ADC1);
#endif
#if (defined(FSL_FEATURE_LPADC_HAS_CTRL_CAL_REQ) && FSL_FEATURE_LPADC_HAS_CTRL_CAL_REQ) || (defined(FSL_FEATURE_LPADC_HAS_CFG_CALOFS) && FSL_FEATURE_LPADC_HAS_CFG_CALOFS)
    SDK_DelayAtLeastUs(1U,SystemCoreClock);LPADC_DoAutoCalibration(ADC1);
#endif
    LPADC_GetDefaultConvCommandConfig(&cmd);cmd.channelNumber=8U;cmd.conversionResolutionMode=kLPADC_ConversionResolutionHigh;LPADC_SetConvCommandConfig(ADC1,1U,&cmd);
    LPADC_GetDefaultConvTriggerConfig(&trig);trig.targetCommandId=1U;trig.enableHardwareTrigger=false;LPADC_SetConvTriggerConfig(ADC1,0U,&trig);
}
static void adc_service(uint32_t now){static uint32_t last;lpadc_conv_result_t r;
    if(adc_pending){bool ready;
#if defined(FSL_FEATURE_LPADC_FIFO_COUNT) && (FSL_FEATURE_LPADC_FIFO_COUNT==2U)
    ready=LPADC_GetConvResult(ADC1,&r,0U);
#else
    ready=LPADC_GetConvResult(ADC1,&r);
#endif
    if(ready){adc_pending=false;adc_sum+=r.convValue;if(++adc_n==8U){threshold=park_threshold(adc_sum/8U);adc_sum=0U;adc_n=0U;}}}
    if(!adc_pending&&(uint32_t)(now-last)>=12U){last=now;adc_pending=true;LPADC_DoSoftwareTrigger(ADC1,1U);}}
static void sonar_service(uint32_t now){
    if(echo_state==3U){uint32_t p=pulse;echo_state=0U;if(p>=100U&&p<=30000U){mm=park_distance(p,temp_centi);valid=true;failures=0U;}else{valid=false;if(failures<5U)++failures;}}
    if((echo_state==1U||echo_state==2U)&&(uint32_t)(now-ping_at)>=30U){DisableIRQ(CTIMER0_IRQn);if(echo_state!=3U){echo_state=0U;CTIMER0->CCR=0U;CTIMER0->IR=1UL<<4U;valid=false;if(failures<5U)++failures;}EnableIRQ(CTIMER0_IRQn);}
    if(echo_state==0U&&(uint32_t)(now-ping_at)>=70U){ping_at=now;DisableIRQ(CTIMER0_IRQn);CTIMER0->CCR=0U;CTIMER0->IR=1UL<<4U;echo_state=1U;CTIMER_SetupCapture(CTIMER0,kCTIMER_Capture_0,kCTIMER_Capture_RiseEdge,true);EnableIRQ(CTIMER0_IRQn);
        GPIO_PinWrite(GPIO3,TRIG,1U);SDK_DelayAtLeastUs(12U,SystemCoreClock);GPIO_PinWrite(GPIO3,TRIG,0U);}
    if(failures>=5U)fault=true;
}
static const char *mode(void){return fault?"FALLA":paused?"PAUSA":manual?"MANUAL":"AUTO";}
static void outputs(void){alarm=!paused&&!fault&&!manual&&valid&&park_alarm(alarm,mm,threshold);GPIO_PinWrite(GPIO3,BUZZ,alarm?1U:0U);pwm_set(paused||fault?0U:manual?manual_duty:valid?park_duty(mm):0U);static unsigned last_dac=4096U;unsigned d=valid?park_dac(mm):0U;if(d!=last_dac){DAC_SetData(DAC0,d);last_dac=d;}}
static void button_service(uint32_t now){static bool stable, candidate, tracking=true;static uint32_t changed;
    if(button_edge){button_edge=false;tracking=true;}
    if(!tracking)return;
    bool pressed=GPIO_PinRead(GPIO1,BUTTON)==0U;
    if(pressed!=candidate){candidate=pressed;changed=now;}
    if((uint32_t)(now-changed)>=30U){if(stable!=candidate){stable=candidate;if(stable){if(fault){fault=false;failures=0U;}else paused=!paused;}}tracking=false;}}
static void uart_init(void){lpuart_config_t c;LPUART_GetDefaultConfig(&c);c.baudRate_Bps=115200U;c.parityMode=kLPUART_ParityDisabled;c.stopBitCount=kLPUART_OneStopBit;c.enableTx=true;c.enableRx=true;LPUART_Init(LPUART0,&c,BOARD_DEBUG_UART_CLK_FREQ);LPUART_EnableInterrupts(LPUART0,kLPUART_RxDataRegFullInterruptEnable);EnableIRQ(LPUART0_IRQn);}
void LPUART0_IRQHandler(void){uint32_t f=LPUART_GetStatusFlags(LPUART0);if(f&kLPUART_RxDataRegFullFlag){uint8_t b=LPUART_ReadByte(LPUART0);uint16_t n=(rh+1U)%256U;if(n!=rt){rx[rh]=b;rh=n;}else overflow=true;}
    if(f&kLPUART_TxDataRegEmptyFlag){if(tt!=th){LPUART_WriteByte(LPUART0,tx[tt]);tt=(tt+1U)%512U;}else LPUART_DisableInterrupts(LPUART0,kLPUART_TxDataRegEmptyInterruptEnable);}SDK_ISR_EXIT_BARRIER;}
static void send(const char *s){size_t n=strlen(s);DisableIRQ(LPUART0_IRQn);if(n<=(tt+512U-th-1U)%512U){while(*s){tx[th]=(uint8_t)*s++;th=(th+1U)%512U;}LPUART_EnableInterrupts(LPUART0,kLPUART_TxDataRegEmptyInterruptEnable);}EnableIRQ(LPUART0_IRQn);}
static void report(void){char s[160];(void)snprintf(s,sizeof(s),"t=%lu;Dmm=%lu;VALID=%u;THR=%u;TEMPc100=%ld;TEMP_OK=%u;LCD=%u;MODE=%s;ALARM=%u;DAC=%u\r\n",(unsigned long)ms,(unsigned long)mm,valid?1U:0U,threshold,(long)temp_centi,temp_ok?1U:0U,lcd_ok?1U:0U,mode(),alarm?1U:0U,valid?park_dac(mm):0U);send(s);}
static void command(char *s){if(!strcmp(s,"STATUS")){report();return;}if(!strcmp(s,"START")){paused=false;}else if(!strcmp(s,"STOP")){paused=true;}else if(!strcmp(s,"RESET")){fault=false;failures=0U;paused=false;}else if(!strcmp(s,"MODE AUTO")){manual=false;}else if(!strcmp(s,"MODE MANUAL")){manual=true;}else if(!strncmp(s,"DUTY ",5U)){unsigned n=0U;const char *p=s+5;if(!manual||!*p){send("ERR\r\n");return;}while(*p){if(*p<'0'||*p>'9'||n>100U){send("ERR\r\n");return;}n=n*10U+(unsigned)(*p++-'0');}if(n>100U){send("ERR\r\n");return;}manual_duty=n;}else if(!strcmp(s,"HELP")){send("STATUS START STOP RESET MODE AUTO MODE MANUAL DUTY 0..100\r\n");return;}else{send("ERR\r\n");return;}send("OK\r\n");}
static void uart_service(void){static char line[64];static unsigned n;static bool drop,cr;unsigned budget=64U;
    if(overflow){DisableIRQ(LPUART0_IRQn);overflow=false;rt=rh;EnableIRQ(LPUART0_IRQn);drop=true;}
    while(rt!=rh&&budget--){char c=(char)rx[rt];rt=(rt+1U)%256U;if(c=='\n'&&cr){cr=false;continue;}cr=c=='\r';if(c=='\n'||c=='\r'){if(drop)send("ERR OVERFLOW\r\n");else if(n){line[n]='\0';command(line);}n=0U;drop=false;}else if(!drop){if(n<63U)line[n++]=c;else drop=true;}}}
int main(void){BOARD_InitHardware();adc_init();uart_init();timers_init();dac_init();bus_init();GPIO_SetPinInterruptChannel(GPIO1,BUTTON,kGPIO_InterruptOutput0);GPIO_GpioClearInterruptFlags(GPIO1,1UL<<BUTTON);GPIO_SetPinInterruptConfig(GPIO1,BUTTON,kGPIO_InterruptEitherEdge);EnableIRQ(GPIO1_IRQn);send("ParkSense listo. HELP\r\n");uint32_t report_at=0U;
    for(;;){uint32_t now=ms;sonar_service(now);adc_service(now);button_service(now);uart_service();outputs();bus_service(now,mm,threshold,mode(),valid);if((uint32_t)(now-report_at)>=1000U){report_at=now;report();}}}
