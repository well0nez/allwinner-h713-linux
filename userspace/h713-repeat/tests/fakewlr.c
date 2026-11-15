/* a stand-in for libwlroots: the function cage calls, which says what it was given */
#include <stdint.h>
#include <stdio.h>
struct wlr_keyboard;
void wlr_keyboard_set_repeat_info(struct wlr_keyboard *kb, int32_t rate, int32_t delay)
{
	(void)kb;
	printf("%d %d\n", rate, delay);
}
