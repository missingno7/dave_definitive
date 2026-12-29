#include "present.h"
// Keep the independent C renderer and its private layout in this translation unit.
static struct present screen;
int reference_init(const struct data_bundle* data, unsigned mode) {
    return present_init(&screen, &data->presentation, &data->constants, mode);
}
const uint8_t* reference_frame(const struct frame_output* batch) {
    unsigned failed = 0;
    return present_frame(&screen, batch, &failed) ? screen.pixels : NULL;
}
