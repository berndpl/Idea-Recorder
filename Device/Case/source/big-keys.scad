// CC BY-SA 4.0; see ../README.md.
// Larger keycap faces on the unchanged compact-dome captive flanges and
// free-travel heel. Coordinates are in the 5.65 mm split frame.
use <screwless-case.scad>

split = 5.65;
switch_y = -14.4;
crown_base = 21.68;
crown_rise = 1.60;
edge_round = .30;
heel = 17.55+.15;
face_r_switch = 4.0;
face_r_select = 3.8;
// Flanges stretch up and down so the larger faces stay captive; their
// width along the case is fixed by the 10.5 mm switch pitch.
flange_ext = .60;
select_span = 1.2;

function is_switch(y) = y == switch_y;
function face_r(y) = is_switch(y) ? face_r_switch : face_r_select;
function face_span(y) = is_switch(y) ? 0 : select_span;

module outline(r,span,ext=0) {
    hull() for (v=[-span,span], w=[-ext,ext]) translate([w,v]) circle(r=r);
}

module along_x(x0,x1,y,r,span,ext=0) {
    translate([x0,y,split]) rotate([0,90,0])
        linear_extrude(x1-x0) outline(r,span,ext);
}

module face(x0,x1,y,grow=0) { along_x(x0,x1,y,face_r(y)+grow,face_span(y)); }

// Flanges keep their top and bottom catch but are trimmed to the face's
// length along the case, so the wall between the two keys stays solid.
module big_flange(x0,x1,y,clear=0) {
    reach = face_r(y)+face_span(y)+clear;
    intersection() {
        along_x(x0,x1,y,(is_switch(y) ? 4 : 3.8)+.40+clear,is_switch(y) ? 0 : 1.20,flange_ext);
        box([-30,y-reach,1.72-clear],[30,y+reach,11]);
    }
}

module crown(y) {
    r = face_r(y);
    edge_center = r-edge_round;
    sagitta = crown_rise-edge_round;
    sphere_r = (edge_center*edge_center+sagitta*sagitta)/(2*sagitta)+edge_round;
    join = asin(edge_center/(sphere_r-edge_round));
    center_x = crown_base+crown_rise-sphere_r;
    hull() {
        for (i=[0:8]) {
            a = join*i/8;
            x = crown_base+edge_round*sin(a);
            face(x-.01,x,y,edge_round*(cos(a)-1));
        }
        for (i=[1:16]) {
            a = join*(1-i/16);
            x = center_x+sphere_r*cos(a);
            face(x-.01,x,y,max(.025,sphere_r*sin(a))-r);
        }
    }
}

module big_keycap(y,s=0) {
    translate([-s,0,0]) difference() {
        union() {
            difference() {
                big_flange(17.20,19.25,y);
                translate([0,y,0]) side_profile(
                    [[16.95,6.8],[17.20,6.8],[17.39,7.13],[17.39,11],[16.95,11]],12);
            }
            face(19.20,crown_base,y);
            crown(y);
        }
        box([-30,-30,-30],[heel,30,30]);
    }
}

module big_openings(keys) { for (y=keys) face(19.50,24,y,.25); }
module big_pockets(keys) { for (y=keys) big_flange(16.8,19.52,y,.18); }

module big_buttons_print(keys) {
    translate([-heel,0,0]) for (y=keys)
        translate([heel,y,0]) rotate([0,-90,0])
            translate([-heel,-y,-split]) big_keycap(y);
}
