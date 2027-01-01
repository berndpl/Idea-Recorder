// SD-clearance clean skin that seats fully at the USB-C end. The original
// clean-skin front held the board almost tight: about 0.15 mm around the
// USB-C receptacle and the board's end edges, and 0.2-0.24 mm of overlap on
// the part beside the USB-C and on the microSD socket. Printed openings come
// out slightly small, so the front rested on the board there and could not
// close fully at that end. The front is now cut 0.3 mm clear of the whole
// board envelope (PCB and every modelled part); the display seat, rail,
// snaps and outside are unchanged.
include <clean-skin-print-sd-clear.scad>

board_clear = 0.30;

module front_base() {
    difference() {
        union() { clean_front(); led_refill(); raised() groove_fill(); }
        led_hole();
        end_mic_holes();
        sd_lip_cut();
        board_frame() waveshare_controller(board_clear);
    }
}

// Build order: front-assembled, then rail (clean-skin-print-usb-clear-rail.scad), then back.
module front_closed() { import("clean-skin-print-usb-clear-front-assembled.stl", convexity=10); }
module print_rear() {
    difference() {
        union() {
            support_free(depth-seam+2) {
                union() { render() clean_rear(); import("clean-skin-print-usb-clear-rail.off", convexity=10); }
                render() rear_zone();
                envelope(0);
            }
            render() swell();
        }
        strap_slot();
    }
}
