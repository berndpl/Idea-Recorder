// Board-clearance clean skin with a deeper, wider SD pocket. In print the
// card still touched the front along the pocket's outer face and at its
// corner end, so the real card reaches further than the modelled one. The
// pocket in both halves now goes 0.5 mm deeper into the +X wall (0.9 mm outer
// wall left, two 0.4 mm perimeters) and 0.8 mm further towards the corner;
// the keys side is unchanged because the key cut sits right next to it.
include <clean-skin-print-usb-clear.scad>

sd_reach = 20.8;      // was 20.3; outer wall 0.9 mm
sd_clear_hi = 2.3;    // was 1.5, towards the corner

// Build order: front-assembled, then rail (clean-skin-print-sd-deep-rail.scad), then back.
module front_closed() { import("clean-skin-print-sd-deep-front-assembled.stl", convexity=10); }
module print_rear() {
    difference() {
        union() {
            support_free(depth-seam+2) {
                union() { render() clean_rear(); import("clean-skin-print-sd-deep-rail.off", convexity=10); }
                render() rear_zone();
                envelope(0);
            }
            render() swell();
        }
        strap_slot();
    }
}
