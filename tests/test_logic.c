#include <assert.h>
#include "park_logic.h"
int main(void){assert(park_distance(2912,2000)==500);assert(park_threshold(0)==10);assert(park_threshold(65535)==100);assert(park_duty(1000)==0);assert(park_duty(500)==50);assert(park_alarm(false,300,30));assert(park_alarm(true,340,30));assert(!park_alarm(true,350,30));assert(park_dac(0)==0);assert(park_dac(3000)==3723);return 0;}
