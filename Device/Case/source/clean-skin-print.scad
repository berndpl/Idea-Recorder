// CC BY-SA 4.0; see ../README.md.
// clean-skin made support-free for the A1 mini (0.20 mm layers): each shell
// is sliced layer by layer and every overhang is carried down at 45 degrees,
// but only inside the outer skin and away from the board, display, battery,
// switches, keycap travel, microSD, the other half and all openings. The two
// openings that have a roof in print get self-supporting peaked roofs.
include <clean-skin.scad>
part = "none";
print_part = "assembly";
layer = 0.2;

module slice2d(z) projection(cut=true) translate([0,0,-z]) children();

// Layer k gets every slice above it shrunk by one layer width per layer
// (45 degrees); the result is then kept only inside the allowed zone.
// Pockets roofed over at one level are filled all the way down. Outside the
// body counts as solid while shrinking, and slits narrower than 2 x `close`
// are bridged first, so the fill only recedes from real inside faces and
// stays fused to thin walls instead of tapering to a hanging point.
// children(0): the part, children(1): the allowed zone, children(2): body.
close = 0.4;
module support_free(height) {
    n = ceil(height/layer);
    union() {
        children(0);
        intersection() {
            union() for (k=[0:n-2]) translate([0,0,layer*k]) linear_extrude(layer)
                union() for (j=[k+1:n-1])
                    offset(delta=-(j-k)*layer-close) offset(delta=close) union() {
                        slice2d(layer*(j+.5)) children(0);
                        difference() { square(200,center=true); slice2d(layer*(j+.5)) children(2); }
                    }
            children(1);
        }
    }
}

// Everything the added material must stay clear of, in case coordinates.
module internals_keepout() {
    board_frame() waveshare_controller(.30);
    board_frame() waveshare_display(.25);
    board_frame() for (i=[0:1]) waveshare_button(i,.30);
    battery_cell(battery_clear+.2);
    minkowski() { sd_card(); cube(1.0,center=true); }
    sd_space();
    sd_notch();
    raised() { big_openings(keys); big_pockets(keys); }
    for (y=keys) hull() for (s=[-.8,.6]) raised() big_keycap(y,s);
    box([-5.6,-27,7.3],[5.6,-23,12.5]);   // USB-C
}

// Visible openings keep their plain round / pill outline for round_skin mm
// in from the outer surface. Behind that, hidden in the wall, they get a
// 45 degree peak toward the print's up direction so they need no support.
// Bambu still supports a 0.8 mm deep round lip, but not 0.4 mm (one line).
round_skin = 0.4;

// LED / mic pinhole: round 2.8 mm like the original. Its hidden peak faces
// the seam, which is up when the front prints face down.
led_c = [-9.3,11.0];
led_d = 2.8;
module led_box() { box([-10.7,-26,9.6],[-7.9,-23.5,12.4]); }
module wall_hole(d, y_out, y_in, inward) {
    // Round in the skin, teardrop (peak toward -z in case) behind it.
    t = min(round_skin, abs(y_out-y_in));
    y_skin = y_out + inward*t;
    translate([0,y_out-inward*1,0]) rotate([inward*-90,0,0]) cylinder(d=d,h=t+1,$fn=40);
    if (t < abs(y_out-y_in))
        translate([0,y_skin-inward*.01,0]) rotate([inward*-90,0,0]) linear_extrude(abs(y_in-y_skin)+.5)
            hull() { circle(d=d,$fn=40); translate([0,inward*d/2*sqrt(2)]) square(.01,center=true); }
}
module led_hole() { translate([led_c[0],0,led_c[1]]) wall_hole(led_d,-25.9,-23,1); }
// Fill the old square opening inside the wall, then recut the hole.
module led_refill() {
    difference() { intersection() { envelope(0); led_box(); } board_frame() waveshare_controller(.3); }
}

// The SD pocket left a 0.25 mm lip at the seam that would hang in print;
// take the pocket down to the seam (more room around the card).
module sd_lip_cut() { box([17.0,sd_y-sd_w/2-.5,seam-.01],[17+sd_proud+.6,sd_y+sd_w/2+.5,8.6]); }

// Strap tunnel that prints without support. The side slot shows as a plain
// 5 x 3 mm pill in the outer round_skin; behind it the channel gets a single
// 45 degree peak, and one smooth hull roofs the bend from that peak down to
// the floor slot. The strap still sees the same 5 x 3 mm channel.
module eye_tear_section() {
    hull() {
        eye_section();
        translate([-((eye_w-eye_t)/2 + eye_t/2*sqrt(2)),0]) square(.01,center=true);
    }
}
module eyelet_bend_roof() {
    hull() {
        translate([eye_x-.01,eye_y,eye_z]) rotate([0,90,0]) linear_extrude(.01) eye_tear_section();
        translate([eye_x,eye_y,eye_z-eye_bend]) rotate([90,0,0])
            rotate_extrude(angle=90,$fn=48) translate([eye_bend,0]) eye_section();
        translate([eye_x+eye_bend,eye_y,eye_z-eye_bend-.01]) linear_extrude(.01) eye_section();
    }
}
eye_pill_depth = round_skin;
module eyelet_tunnel_printable() {
    union() {
        translate([0,0,-1]) linear_extrude(1.2) slice2d(0.1) eyelet_tunnel();
        if (-21.7+eye_pill_depth < eye_x)
            translate([-21.7+eye_pill_depth,eye_y,eye_z]) rotate([0,90,0])
                linear_extrude(eye_x-(-21.7+eye_pill_depth)+.01) eye_tear_section();
        eyelet_bend_roof();
        eyelet_tunnel();
    }
}

// Extra round mic holes through the +Y end wall, under the three bezel holes
// and opening into the speaker bay.
end_mic_z = 12.4;
module end_mic_holes() {
    for (i=[-1:1]) translate([i*mic_pitch,0,end_mic_z]) wall_hole(mic_d,25.9,23.4,-1);
}

module rear_zone() {
    difference() {
        intersection() { envelope(0); slab(-1,seam); }
        internals_keepout();
        eyelet_tunnel_printable();
    }
}

// The rear's rail and snap beads above the seam, grown by 0.25 mm, plus the
// grooves they click into, so the front's fill never touches the closure.
module rear_closure_keepout() {
    minkowski() { intersection() { clean_rear(); slab(seam-.01,13); } cube(.5,center=true); }
    raised() corner_grooves();
}

module front_zone_case() {
    difference() {
        intersection() { envelope(0); slab(seam,30); }
        internals_keepout();
        rear_closure_keepout();
        window_cut();
        mic_holes();
        end_mic_holes();
        led_hole();
        sd_lip_cut();
        box([-speaker_gap/2,18.3,11.5],[speaker_gap/2,24.0,15.1]);   // speaker bay
    }
}
speaker_gap = 15.2;

module to_front_print() { translate([0,0,depth]) rotate([0,180,0]) children(); }

module print_rear() {
    difference() {
        support_free(depth-seam+2) { render() clean_rear(); render() rear_zone(); envelope(0); }
        eyelet_tunnel_printable();
    }
}
module front_base() {
    difference() {
        union() { clean_front(); led_refill(); }
        led_hole();
        end_mic_holes();
        sd_lip_cut();
    }
}
module print_front() {
    support_free(depth-seam) {
        render() to_front_print() front_base();
        render() to_front_print() front_zone_case();
        to_front_print() envelope(0);
    }
}
module print_front_assembled() { to_front_print() print_front(); }

if (print_part=="back") print_rear();
else if (print_part=="front") print_front();
else if (print_part=="front-assembled") print_front_assembled();
else if (print_part=="buttons") big_buttons_print(keys);
else if (print_part=="buttons-assembled") raised() for(y=keys) big_keycap(y);
else if (print_part=="closure-check") intersection() { print_rear(); translate([0,0,gap]) print_front_assembled(); }
else if (print_part=="board-check") intersection() { board_frame() waveshare_controller(0); print_rear(); }
else if (print_part=="board-front-check") intersection() { board_frame() waveshare_controller(0); print_front_assembled(); }
else if (print_part=="display-check") intersection() {
    translate([0,0,-display_drop]) board_frame() waveshare_display(0); print_front_assembled();
}
else if (print_part=="battery-check") intersection() {
    battery_cell(battery_clear); union() { print_rear(); board_frame() waveshare_controller(0); }
}
else if (print_part=="switch-check") intersection() {
    board_frame() for (i=[0:1]) waveshare_button(i,0); union() { print_rear(); print_front_assembled(); }
}
else if (print_part=="button-check") intersection() {
    raised() for(y=keys) big_keycap(y,stroke);
    union() { print_rear(); print_front_assembled(); if (stroke >= 0) raised() pcb_witness(); }
}
else if (print_part=="sd-check") intersection() {
    minkowski() { sd_card(); cube(.6,center=true); }
    union() { print_rear(); print_front_assembled(); }
}
else if (print_part=="added-rear") difference() { print_rear(); clean_rear(); }
else if (print_part=="added-front") difference() { print_front_assembled(); clean_front(); }
else if (print_part=="internals-board") board_frame() waveshare_controller(0);
else if (print_part=="internals-display") board_frame() waveshare_display(0);
else if (print_part=="internals-battery") battery_cell(0);
else if (print_part=="internals-sd") sd_card();
else if (print_part=="plate") {
    color("#537b82") render() print_rear();
    color("#d8b78f") translate([49,0,0]) render() print_front();
    color("#ece6da") translate([60,-30.5,0]) render() big_buttons_print(keys);
}
else if (print_part!="none") {
    color("#537b82") render() print_rear();
    color("#d8b78f") translate([0,0,print_part=="opened" ? 15 : 0]) render() print_front_assembled();
    color("#ece6da") render() raised() for(y=keys) big_keycap(y);
}
