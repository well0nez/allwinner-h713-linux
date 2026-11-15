/* a stand-in for cage: what seat.c does (25 a second after 600 ms) */
#include <stdint.h>
struct wlr_keyboard;
void wlr_keyboard_set_repeat_info(struct wlr_keyboard *kb, int32_t rate, int32_t delay);
int main(void)
{
	wlr_keyboard_set_repeat_info((struct wlr_keyboard *)0, 25, 600);
	return 0;
}
