// Sprout desk pet + dock enclosures, v3: servo in the head, fixed neck, shorter base
// OpenSCAD: pick a part, F5 to preview, F6 to render, File > Export > STL.
// Printer: Bambu Lab, 256 x 256 mm plate. All sizes in mm.

part = "assembly";  // assembly, pet_base, pet_lid, neck, head_front, head_back,
                    // dock_base, dock_tray
$fn = 56;

// ===================== COMMON =====================
wall    = 2.0;
floor_t = 2.0;
fit     = 0.3;     // clearance between parts that slot together
m25_pilot = 2.2;   // M2.5 nylon screw threads into plastic
m25_clear = 2.8;
m4_clear  = 4.5;   // M4 screws for the load cell

// ===================== PET PCB (from PCB1 file) =====================
pet_w = 61.1;  pet_l = 62.2;  pcb_t = 1.6;
pet_holes = [[3.51,3.51],[57.58,3.51],[3.51,58.72],[57.58,58.72]];
standoff_h = 10;                 // battery (7 mm) + its taped cable fit under the board
feather_cx  = 27.55;             // Feather center along board X (USB end at board Y = pet_l)
usb_center_above_pcb = 5.7;      // Feather soldered on male pins (2.5 spacer + 3.2)
rj45_cy     = 26.2;              // RJ45 header center along board Y (left edge, X = 2.5)
rj45_reach  = 21.5;              // jack front sticks out this far past the board's left edge
rj45_open   = [16.0, 15.5];      // wall opening, width x height (jack face is 15 x 15)
rj45_bottom = 4.6;               // jack bottom above PCB top (3 mm ledge + 1.6 breakout)
sw_x        = -8.5;              // slide switch slot, front wall, in the empty corner left of the board (wires run to SW1)

// ===================== PET BASE =====================
m_left  = rj45_reach - wall + 0.0;   // room on the left for the flat RJ45 breakout
m_other = 3;
m_right = 7;                          // right side: room for the lid screw posts beside the board
base_in_w = m_left + pet_w + m_right;
base_in_l = m_other + pet_l + m_other;
base_in_h = 35;   // tallest inside: RJ45 jack and upright MiniBoost, about 34 mm
base_r = 5;
base_w = base_in_w + 2*wall;  base_l = base_in_l + 2*wall;  base_h = base_in_h + floor_t;
pcb_origin = [wall + m_left, wall + m_other, floor_t + standoff_h];   // board's lower-left corner
pcb_top = floor_t + standoff_h + pcb_t;
batt = [60, 36, 7];

// ===================== SERVO (in the head) + HORN + FIXED NECK =====================
// The servo hangs upside down inside the head, shaft pointing down. Its horn screws onto
// the top of a fixed neck, so when the servo turns, the servo body and the head turn around it.
servo_body = [22.8, 11.5];
servo_tab_holes = 27.5;
servo_shaft_off = 6;          // shaft center to body center
horn_to_tab = 10;             // horn plate (bottom) up to the servo tabs. MEASURE with the horn on the shaft.
horn_d = 22.5;  horn_plate_t = 0.5;  horn_hub_hole = 9;  horn_screw_r = 10;
lid_t = 3;
neck_xy = [base_w/2, base_l/2];
neck_od = 16;  neck_id = 11;  neck_len = 24;   // flange top to top disc
neck_flange_d = 28;  neck_disc_d = 27;  neck_disc_t = 3;
ring_h = 4;                   // ring in the head floor around the neck disc (takes side pokes)

// ===================== HEAD + DISPLAY (Adafruit 4311) =====================
disp_board = [59.2, 35.5, 3.7];
disp_window = [42, 32];
disp_fit = 1.0;          // extra room around the display board in its pocket (prints come out tight)
head = [68, 32, 52];   head_r = 7;   back_t = 2;
touch_pad = [34, 18];  touch_t = 1.2;

// ===================== DOCK =====================
dock = [190, 102, 38];  dock_r = 6;  tray_gap = 1.0;  tray_t = 1.5;
phone = [171, 86];                      // phone in case + 1 mm, outline lip on the tray
coil = [53, 53, 4];                     // Qi coil plate, held under the tray center
lc = [75, 12.7, 12.7];                  // load cell, M4 x4: 5.5, 15.5, 59.5, 69.5 from one end
lc_holes = [5.5, 15.5, 59.5, 69.5];
lc_x = 73;                              // bar start; free end lands outside the coil
pad_h = 9;                              // tray pad height: keeps the bar 5 mm below the coil holder (clears the wire bump)
lc_riser_h = dock[2] - tray_t - pad_h - lc[2] - floor_t;   // free end touches the tray pad
dock_pcb = [34.8, 40.5];
dock_holes = [[2.16,1.78],[32.64,2.16],[2.03,38.48],[32.77,38.48]];
dock_pcb_xy = [6, 80];                  // board placed with its RJ45 edge toward the back wall
dock_standoff = 4;
usbc_x = 50;  usbc_board = [20.4, 14.2];  usbc_open = [12, 7];

// ===================== HELPERS =====================
module rbox(s, r) { hull() for (x=[r,s[0]-r], y=[r,s[1]-r]) translate([x,y,0]) cylinder(r=r, h=s[2]); }
module shell(s, r, t, ft) { difference() { rbox(s, r); translate([t,t,ft]) rbox([s[0]-2*t, s[1]-2*t, s[2]], max(r-t,0.5)); } }

// ===================== PET BASE =====================
module pet_base() {
    difference() {
        union() {
            shell([base_w, base_l, base_h], base_r, wall, floor_t);
            for (h=pet_holes) translate([pcb_origin[0]+h[0], pcb_origin[1]+h[1], 0]) cylinder(d=6, h=floor_t+standoff_h);
            for (x=[wall+3, base_w-wall-3], y=[wall+3, base_l-wall-3]) translate([x,y,0]) cylinder(d=6, h=base_h);
            // battery rails under the board
            translate([pcb_origin[0]+pet_w/2-batt[0]/2-1.5, pcb_origin[1]+pet_l/2-batt[1]/2-1.5, 0])
                difference() { cube([batt[0]+3, batt[1]+3, floor_t+3]); translate([1.5,1.5,floor_t]) cube([batt[0], batt[1], 9]);
                               translate([-1, 8, floor_t]) cube([batt[0]+5, batt[1]-13, 9]); }
            // ledge that holds the flat RJ45 breakout at 3 mm above the PCB
            translate([wall, pcb_origin[1]+rj45_cy-9, 0]) cube([m_left-0.5, 18, pcb_top+3]);
            // switch pocket on the inside of the front wall. The switch lies on its side,
            // slider facing the wall, pins pointing inward (body 11.6 x 4.0 x 5.4)
            translate([pcb_origin[0]+sw_x-7.8, wall-0.5, 0]) difference() {     // solid down to the floor: prints with no support
                cube([15.6, 7.9, pcb_top+2+7.6]); translate([1.8, -0.01, pcb_top+2+1.6]) cube([12.0, 6.1, 7]); }
        }
        for (h=pet_holes) translate([pcb_origin[0]+h[0], pcb_origin[1]+h[1], floor_t]) cylinder(d=m25_pilot, h=standoff_h+1);
        for (x=[wall+3, base_w-wall-3], y=[wall+3, base_l-wall-3]) translate([x,y,base_h-10]) cylinder(d=m25_pilot, h=11);
        // USB-C (back wall), centered on the Feather
        translate([pcb_origin[0]+feather_cx-6, base_l-wall-1, pcb_top+usb_center_above_pcb-4.5]) cube([12, wall+2, 9]);
        // RJ45 (left wall), snug around the jack
        translate([-1, pcb_origin[1]+rj45_cy-rj45_open[0]/2, pcb_top+rj45_bottom-0.3]) cube([wall+2, rj45_open[0], rj45_open[1]]);
        // slide switch: thinned wall + slot (slider 2 x 2, travel 2.5)
        translate([pcb_origin[0]+sw_x-6, wall-0.8, pcb_top+3.5]) cube([12, 1.5, 4.4]);          // wall thinned to 1.2 mm
        translate([pcb_origin[0]+sw_x-2.55, -1, pcb_top+3.6+2.0-1.3]) cube([5.1, wall+2, 2.6]);   // slot: slider 2 + travel 2.5
        // vents near the MiniBoost
        for (i=[0:3]) translate([base_w-wall-1, pcb_origin[1]+38+i*6, pcb_top+6]) cube([wall+2, 2.5, 14]);
    }
}

// ===================== PET LID (neck bolts on top) =====================
module pet_lid() {
    difference() {
        union() {
            rbox([base_w, base_l, lid_t], base_r);
            difference() {                                                       // lip, notched around the corner posts
                translate([wall+fit, wall+fit, -2]) difference() {
                    rbox([base_in_w-2*fit, base_in_l-2*fit, 2], base_r-wall);
                    translate([1.5,1.5,-1]) rbox([base_in_w-2*fit-3, base_in_l-2*fit-3, 4], base_r-wall-1); }
                for (x=[wall+3, base_w-wall-3], y=[wall+3, base_l-wall-3]) translate([x,y,-3]) cylinder(d=7, h=4);
            }
            for (a=[30,150,270]) translate([neck_xy[0], neck_xy[1], -5]) rotate([0,0,a]) translate([neck_flange_d/2-3.5,0,0]) cylinder(d=6, h=5);   // bosses for the neck screws
        }
        translate([neck_xy[0], neck_xy[1], -6]) cylinder(d=neck_id, h=lid_t+12);       // wires up into the neck
        for (a=[30,150,270]) translate([neck_xy[0], neck_xy[1], -6]) rotate([0,0,a]) translate([neck_flange_d/2-3.5,0,0]) cylinder(d=m25_pilot, h=lid_t+7);
        for (x=[wall+3, base_w-wall-3], y=[wall+3, base_l-wall-3]) translate([x,y,-3]) cylinder(d=m25_clear, h=lid_t+4);
    }
}

// ===================== FIXED NECK (horn on top) =====================
module neck() {
    difference() {
        union() {
            cylinder(d=neck_flange_d, h=3);                                   // bolts to the lid
            cylinder(d=neck_od, h=neck_len);
            translate([0,0,neck_len]) cylinder(d=neck_disc_d, h=neck_disc_t);   // sits inside the head's ring
        }
        translate([0,0,-1]) cylinder(d=neck_id, h=neck_len+1);                // hollow for wires
        translate([0,0,neck_len-1]) cylinder(d=horn_hub_hole, h=neck_disc_t+2);  // hub + reach the horn's center screw from below
        translate([0,0,neck_len+neck_disc_t-horn_plate_t-0.3]) cylinder(d=horn_d+0.6, h=1);   // horn disc pocket
        for (a=[0,180]) rotate([0,0,a]) translate([horn_screw_r,0,neck_len-1]) cylinder(d=1.6, h=neck_disc_t+2);
        translate([-4, 0, neck_len-13]) cube([8, neck_od, 10]);               // wire window, facing the back
        for (a=[30,150,270]) rotate([0,0,a]) translate([neck_flange_d/2-3.5,0,-1]) cylinder(d=m25_clear, h=5);
    }
}

// ===================== HEAD (display in front, servo behind it) =====================
module head_front() {
    w=head[0]; d=head[1]; h=head[2]; dz=h/2+3;
    cx=w/2; cy=d/2;                                       // neck axis
    disc_top = wall + ring_h - 0.5;                        // top of the neck disc, in head coordinates
    tab_z = disc_top - horn_plate_t + horn_to_tab;        // where the servo tabs rest
    difference() {
        union() {
            difference() {
                hull() for (x=[head_r,w-head_r], z=[head_r,h-head_r]) translate([x,0,z]) rotate([-90,0,0]) cylinder(r=head_r, h=d);
                hull() for (x=[head_r,w-head_r], z=[head_r,h-head_r]) translate([x,wall,z]) rotate([-90,0,0]) cylinder(r=head_r-wall, h=d);
            }
            translate([w/2-disp_board[0]/2-2-disp_fit/2, wall, dz-disp_board[1]/2-2-disp_fit/2]) difference() {
                cube([disp_board[0]+4+disp_fit, disp_board[2]+1.5, disp_board[1]+4+disp_fit]);
                translate([2, -1, 2]) cube([disp_board[0]+disp_fit, disp_board[2]+4, disp_board[1]+disp_fit]);   // open at the back: display drops in from behind
            }
            translate([cx, cy, 0]) cylinder(d=neck_disc_d+0.8+4, h=wall+ring_h);            // ring around the neck disc
            for (s=[-1,1]) translate([cx-servo_shaft_off+s*servo_tab_holes/2, cy, 0]) cylinder(d=6, h=tab_z);   // servo posts
            for (x=[head_r, w-head_r], z=[head_r, h-head_r]) translate([x, d-8, z]) rotate([-90,0,0]) cylinder(d=6, h=8);
            translate([w*0.27, d/2, h]) { cylinder(d=3, h=10); translate([3,0,10]) rotate([0,60,0]) scale([1.6,0.6,0.35]) sphere(d=10); }
        }
        translate([w/2-disp_window[0]/2, -1, dz-disp_window[1]/2]) cube([disp_window[0], wall+2, disp_window[1]]);
        translate([cx, cy, -1]) cylinder(d=neck_disc_d+0.8, h=wall+ring_h+2);           // neck disc passes up into the ring
        // wire slot in the floor behind the ring, wide enough for the head to turn +-60 degrees
        translate([cx, cy, -1]) rotate([0,0,90-65]) rotate_extrude(angle=130) translate([neck_disc_d/2+2.8, 0]) square([5, wall+2]);
        for (s=[-1,1]) translate([cx-servo_shaft_off+s*servo_tab_holes/2, cy, tab_z-6]) cylinder(d=1.8, h=7);
        for (x=[head_r, w-head_r], z=[head_r, h-head_r]) translate([x, d-9, z]) rotate([-90,0,0]) cylinder(d=m25_pilot, h=10);
        translate([w/2-touch_pad[0]/2, d/2-touch_pad[1]/2+2, h-wall-0.01]) cube([touch_pad[0], touch_pad[1], wall-touch_t]);
    }
}
module head_back() {
    w=head[0]; h=head[2];
    difference() {
        union() {
            hull() for (x=[head_r,w-head_r], z=[head_r,h-head_r]) translate([x,0,z]) rotate([-90,0,0]) cylinder(r=head_r, h=back_t);
            rib = head[1]-wall-disp_board[2]-0.2;      // reaches the back of the display (slight press)
            for (x=[w/2-24, w/2+20]) translate([x-1, -rib, h/2+3-8]) cube([2, rib, 16]);
        }
        for (x=[head_r, w-head_r], z=[head_r, h-head_r]) translate([x,-1,z]) rotate([-90,0,0]) cylinder(d=m25_clear, h=back_t+2);
        for (i=[-1:1], j=[-1:1]) translate([w/2+12+i*4, -1, h-14+j*4]) rotate([-90,0,0]) cylinder(d=2, h=back_t+2);   // buzzer holes, upper right
    }
}

// ===================== DOCK =====================
module dock_base() {
    L=dock[0]; W=dock[1]; H=dock[2];
    difference() {
        union() {
            shell([L,W,H], dock_r, wall, floor_t);
            // load cell riser (fixed end, holes at 5.5 and 15.5)
            translate([lc_x-1, W/2-lc[1]/2-2, 0]) cube([22, lc[1]+4, floor_t+lc_riser_h]);
            // overload stops: tray can only press about 1 mm
            for (xy=[[14,14],[L-14,14],[100,W-14],[L-14,W-14]]) translate([xy[0],xy[1],0]) cylinder(d=8, h=H-tray_t-5-1);   // under the tray ribs, clear of the RJ45 breakout and USB-C
            // dock PCB standoffs (board rotated: its X runs toward the front, RJ45 edge at the back)
            for (h=dock_holes) translate([dock_pcb_xy[0]+h[1], dock_pcb_xy[1]-h[0], 0]) cylinder(d=6, h=floor_t+dock_standoff);
            // flat ledge under the RJ45 breakout, between the board and the back wall
            translate([dock_pcb_xy[0]+4.95-1, dock_pcb_xy[1], 0]) cube([20, W-wall-dock_pcb_xy[1], floor_t+dock_standoff+pcb_t+3]);
            // USB-C breakout standoffs (its two holes sit beside the port; measure to confirm)
            for (dx=[-8, 8]) translate([usbc_x+usbc_board[0]/2+dx, W-wall-2.5, 0]) cylinder(d=5.5, h=floor_t+3);
        }
        for (hx=[lc_holes[0], lc_holes[1]]) translate([lc_x+hx, W/2, -1]) {
            cylinder(d=m4_clear, h=floor_t+lc_riser_h+2);
            cylinder(d=8.5, h=floor_t+lc_riser_h-4);          // counterbore from below: M4 x 10 reaches the bar
        }
        for (h=dock_holes) translate([dock_pcb_xy[0]+h[1], dock_pcb_xy[1]-h[0], floor_t]) cylinder(d=m25_pilot, h=dock_standoff+1);
        for (dx=[-8, 8]) translate([usbc_x+usbc_board[0]/2+dx, W-wall-2.5, floor_t]) cylinder(d=m25_pilot, h=4);
        // back wall openings: RJ45 (above the ledge) and USB-C
        translate([dock_pcb_xy[0]+13.84-rj45_open[0]/2, W-wall-1, floor_t+dock_standoff+pcb_t+3+1.3]) cube([rj45_open[0], wall+2, rj45_open[1]]);
        translate([usbc_x+usbc_board[0]/2-usbc_open[0]/2, W-wall-1, floor_t+3+3.3-usbc_open[1]/2]) cube([usbc_open[0], wall+2, usbc_open[1]]);
        // vents near the coil
        for (i=[0:6]) translate([L/2-24+i*8, -1, floor_t+8]) cube([3, wall+2, 14]);
    }
}
module dock_tray() {
    L=dock[0]-2*wall-2*tray_gap; W=dock[1]-2*wall-2*tray_gap;
    ox=wall+tray_gap;                          // tray X in dock coordinates = x + ox
    difference() {
        union() {
            rbox([L, W, tray_t], dock_r-wall);
            // phone outline lip, centered so the phone's center lands on the coil
            translate([L/2-phone[0]/2-1, W/2-phone[1]/2-1, tray_t]) difference() {
                cube([phone[0]+2, phone[1]+2, 1]); translate([1,1,-1]) cube([phone[0], phone[1], 3]); }
            // coil holder under the center
            translate([L/2-coil[0]/2-2, W/2-coil[1]/2-2, -coil[2]]) difference() {
                cube([coil[0]+4, coil[1]+4, coil[2]]); translate([2,2,-1]) cube([coil[0], coil[1], coil[2]+2]); }
            for (y=[10, W-12]) translate([4, y, -5]) cube([L-8, 2, 5]);
            // pad on the load cell's free end (holes at 59.5 and 69.5)
            translate([lc_x-ox+54, W/2-9, -pad_h]) cube([21, 18, pad_h]);
        }
        for (hx=[lc_holes[2], lc_holes[3]]) translate([lc_x-ox+hx, W/2, 0]) {
            translate([0,0,-pad_h-1]) cylinder(d=m4_clear, h=pad_h+tray_t+2);
            translate([0,0,tray_t-pad_h+4]) cylinder(d=8, h=pad_h);   // counterbore from the top: M4 x 10, head below the tray surface
        }
    }
}

// ===================== OUTPUT =====================
if (part=="pet_base")   pet_base();
if (part=="pet_lid")    pet_lid();
if (part=="neck")       neck();
if (part=="head_front") head_front();
if (part=="head_back")  head_back();
if (part=="dock_base")  dock_base();
if (part=="dock_tray")  dock_tray();
if (part=="assembly") {
    color("Gainsboro") pet_base();
    color("ForestGreen") translate(pcb_origin) cube([pet_w, pet_l, pcb_t]);
    color("Silver") translate([0,0,base_h]) pet_lid();
    color("Gainsboro") translate([neck_xy[0], neck_xy[1], base_h+lid_t]) neck();
    color("Ivory") translate([neck_xy[0]-head[0]/2, neck_xy[1]-head[1]/2, base_h+lid_t+neck_len-wall-ring_h+neck_disc_t+0.5]) { head_front(); translate([0, head[1], 0]) head_back(); }
    translate([base_w+30, 0, 0]) {
        color("Gainsboro") dock_base();
        color("ForestGreen") translate([dock_pcb_xy[0], dock_pcb_xy[1]-dock_pcb[0], floor_t+dock_standoff]) cube([dock_pcb[1], dock_pcb[0], pcb_t]);
        color("DarkGray") translate([lc_x, dock[1]/2-lc[1]/2, floor_t+lc_riser_h]) cube(lc);
        color("Silver", 0.8) translate([wall+tray_gap, wall+tray_gap, dock[2]-tray_t]) dock_tray();
    }
}
