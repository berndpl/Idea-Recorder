// Case-design reference only, in mm. +Z toward the display, USB-C at Y=0,
// switches on +X. X/Y=0 is the low corner of the bare PCB's bounding box;
// Z=0 is the Waveshare STEP datum (not the PCB surface).
//
// In another SCAD file:
//   use <waveshare-electronics-negative.scad>
//   difference() {
//     your_case_blank();
//     waveshare_electronics_negative();
//     waveshare_access_cuts(); // optional: trim to suit your bezel and walls
//   }
// Screw centers: waveshare_mounting_centers(). Do not print this tool as a case.
// Geometry is a simplified keep-out based on the Waveshare non-touch resource
// STEP (assembly labeled TOUCH). Verify against the actual board revision.

part = "negative"; // [negative,assembled,exploded,controller,display,battery,select,switch]

function waveshare_mounting_centers() = [[3,1.7], [31,1.7], [3,45.7], [31,45.7]];
function waveshare_switch_y() = [20, 9.5]; // Select (REC), Switch (PWR)

module padded_box(low, high, pad) {
    translate(low-pad) cube(high-low+2*pad);
}

module rounded_block(low, high, radius, pad) {
    translate([low.x-pad.x, low.y-pad.y, low.z-pad.z])
        linear_extrude(high.z-low.z+2*pad.z)
            hull()
                for (x = [radius, high.x-low.x+2*pad.x-radius],
                     y = [radius, high.y-low.y+2*pad.y-radius])
                    translate([x,y]) circle(r = radius, $fn = 48);
}

module waveshare_controller(c = 0.30, preserve_mounts = false) {
    pad = [c,c,c];
    difference() {
        rounded_block([0,0,-0.80], [34,47.80,0.20], 1.50+c, pad);
        if (preserve_mounts)
            for (p = waveshare_mounting_centers())
                translate([p.x,p.y,-1.8-c]) cylinder(h = 3+2*c, d = 2.10, $fn = 48);
    }
    // STEP component bounds rounded outwards; deliberate simplification into
    // occupied zones. Keep the PCB envelope solid across its small edge notches.
    for (zone = [
        [[11.25,-0.01,-1.57], [22.80,7.20,1.62]], // USB-C receptacle
        [[18.81,24.60,-1.85], [33.83,40.72,0.61]], // microSD socket
        [[0.94,14.50,-9.01], [7.26,30.25,0.21]], // rear header
        [[0,4.70,-5.50], [4,12.30,0.21]], // left edge components
        [[0,31.60,-5.50], [4,39.20,0.21]],
        [[6.40,0.30,-1.00], [9,3.70,0.21]],
        [[1.17,40.60,-1.00], [7.32,42.59,0.21]],
        [[9.39,25.85,-0.90], [16.58,33.04,0.21]],
        [[12.54,34.90,-2.80], [16.55,39.31,0.21]],
        [[24,0.30,-1.00], [28,4.00,1.50]],
        [[8.90,13.93,0.19], [25.10,19.93,3.00]], // upper flex connector
        [[0.38,17.80,0.19], [7.58,23.80,3.00]]
    ]) padded_box(zone[0], zone[1], pad);
}

module waveshare_display(c = 0.25) {
    pad = [c,c,c];
    padded_box([1.10,4.78,3.45], [32.90,42.10,4.50], pad);
    padded_box([1.10,6.28,1.00], [32.90,42.10,3.50], pad);
    padded_box([8.30,4.78,1.90], [23.30,14.56,3.50], pad); // folded flex zone
}

module waveshare_button(which, c = 0.30, cap_reach = 0) {
    assert(which == 0 || which == 1, "Button index: 0 Select, 1 Switch");
    y = waveshare_switch_y()[which];
    padded_box([30.55,y-2.30,-3.30], [34.55,y+2.30,0.50], [c,c,c]);
    if (cap_reach > 0)
        padded_box([34.20,y-2.60,-3.60], [34.55+cap_reach,y+2.60,0.80], [c,c,c]);
}

// Battery size and rear-stack position are provisional, not measured. The
// Z allowances overlap the header keep-out so subtraction leaves no thin web
// there. Keep the wrapped pouch uncompressed.
module waveshare_battery(size = [35,35,5], center = [17,23.9], top = -9.95,
                         pad = [0.5,0.5,1]) {
    half_xy = [size.x/2,size.y/2,0];
    base = [center.x,center.y,top];
    rounded_block(base-half_xy-[0,0,size.z], base+half_xy, 1.4, pad);
}

// Provisional free volume at the USB-side end of the pouch for tabs and an
// insulated lead loop. Not a verified route to the board's battery connector.
module waveshare_battery_lead(size = [35,35,5], center = [17,23.9], top = -9.95) {
    end_y = center.y-size.y/2;
    translate([center.x-7,end_y-4,top-size.z/2]) cube([8,5.2,1.5]);
}

module waveshare_electronics_negative(board_clearance = 0.30, display_clearance = 0.25,
                                      button_clearance = 0.30, battery_size = [35,35,5],
                                      battery_center = [17,23.9], battery_top = -9.95,
                                      battery_pad = [0.5,0.5,1], include_battery_lead = true,
                                      preserve_mounts = false) {
    union() {
        waveshare_controller(board_clearance, preserve_mounts);
        waveshare_display(display_clearance);
        for (i = [0:1]) waveshare_button(i, button_clearance);
        waveshare_battery(battery_size,battery_center,battery_top,battery_pad);
        if (include_battery_lead) waveshare_battery_lead(battery_size,battery_center,battery_top);
    }
}

// Optional through-wall cutters, kept out of the default occupied-space export.
// Defaults are starting points for the plug, eject stroke, and custom keycaps.
module waveshare_access_cuts(reach = 8, screen_reach = 8, screen_center = [17,24.85],
                            usb = true, sd = true, buttons = true, screen = true) {
    if (usb) padded_box([10.4,-reach,-3], [23.6,1,3], [0,0,0]);
    if (sd) padded_box([33.35,25.60,-2.70], [34+reach,41.60,0.95], [0,0,0]);
    if (buttons) for (i = [0:1]) waveshare_button(i, 0.30, reach);
    if (screen)
        rounded_block([screen_center.x-13.9,screen_center.y-13.9,4.35],
                      [screen_center.x+13.9,screen_center.y+13.9,4.5+screen_reach],
                      0.45, [0,0,0]);
}

module reference_battery() {
    waveshare_battery();
    waveshare_battery_lead();
}

module reference_assembly(exploded = false) {
    color("#4e8b71") waveshare_controller();
    color("#76b4cf") translate([0,0,exploded ? 9 : 0]) waveshare_display();
    color("#d1a256") translate([0,0,exploded ? -9 : 0]) reference_battery();
    color("#d67b62") translate([exploded ? 8 : 0,0,0]) waveshare_button(0);
    color("#ae72a0") translate([exploded ? 8 : 0,0,0]) waveshare_button(1);
}

if (part == "negative") waveshare_electronics_negative();
else if (part == "assembled" || part == "exploded") reference_assembly(part == "exploded");
else if (part == "controller") waveshare_controller();
else if (part == "display") waveshare_display();
else if (part == "battery") reference_battery();
else if (part == "select") waveshare_button(0);
else if (part == "switch") waveshare_button(1);
else assert(false, str("Unknown reference part: ", part));
