// Clean outer body: 43.4 x 51.8 mm, R9 plan corners, equal edge rounds.
case_w = 43.4;
case_l = 51.8;
case_h = 16.25;
plan_r = 9;
edge_r = 2.4;

module envelope(inset=0) {
    r = edge_r-inset;
    hull() for (x=[-1,1], y=[-1,1], z=[edge_r, case_h-edge_r])
        translate([x*(case_w/2-plan_r), y*(case_l/2-plan_r), z])
            rotate_extrude($fn=96) translate([plan_r-edge_r,0]) circle(r=r,$fn=40);
}
