// Made by port/shots.py: GH2's shots for each kind of picture, the best first.
static const struct { const char* venue; const char* shots[CAMERA_KINDS][4]; } table[] = {
    {"battle", {
        [0] = {"flr_far_lft03", "flr_far_lft01", "balcony_rt03", "flr_far_rt02"}, // all far
        [1] = {"flr_near_rt02", "flr_near_rt03_move", "flr_near_lft03", "flr_near_rt03"}, // all near
        [3] = {"band_POV02", "band_POV03", "band_POV01_zoomout", "band_POV01"}, // all behind
        [5] = {"solo", "SOLO_FAR02_rotate", "SOLO_FAR02", "flr_near_lft04.shot"}, // guitar near
        [6] = {"SOLO_NEAR02", "flr_near_rt03_move"}, // guitar close
        [9] = {"flr_near_lft01", "flr_near_rt03_move", "flr_far_lft03", "flr_far_lft02"}, // singer near
        [13] = {"flr_far_lft03", "flr_far_lft01"}, // bass near
        [17] = {"flr_near_rt02"}, // drums near
        [21] = {"flr_near_lft01", "flr_near_lft03", "flr_far_lft02"}, // guitar_singer near
        [23] = {"band_POV02", "band_POV03"}, // guitar_singer behind
        [25] = {"flr_near_lft01", "flr_near_lft03", "flr_far_lft02"}, // bass_singer near
        [29] = {"flr_near_lft01", "flr_near_lft03", "flr_far_lft02"}, // bass_guitar near
    }},
    {"small1", {
        [0] = {"flr_far_rt02", "flr_far_rt01", "balcony_lft01", "balcony_rt02"}, // all far
        [1] = {"flr_near_rt01", "flr_near_rt04", "flr_near_rt03"}, // all near
        [3] = {"band_POV03", "band_POV01", "band_POV02"}, // all behind
        [5] = {"flr_near_rt02", "flr_near_lft01", "flr_near_rt01", "flr_far_lft01_ZOOM"}, // guitar near
        [6] = {"SOLO_NEAR01", "flr_near_rt04", "flr_near_lft02"}, // guitar close
        [7] = {"band_POV03", "band_POV01"}, // guitar behind
        [9] = {"flr_far_lft01_ZOOM", "flr_far_rt02", "flr_near_rt01", "flr_far_rt01"}, // singer near
        [10] = {"flr_near_rt04"}, // singer close
        [11] = {"band_POV03", "band_POV01"}, // singer behind
        [13] = {"flr_far_rt02"}, // bass near
        [14] = {"flr_near_rt04"}, // bass close
        [15] = {"band_POV03"}, // bass behind
        [17] = {"flr_near_rt03", "flr_near_rt01"}, // drums near
        [21] = {"flr_near_rt04"}, // guitar_singer near
        [23] = {"band_POV03", "band_POV01"}, // guitar_singer behind
        [25] = {"flr_near_rt04"}, // bass_singer near
        [27] = {"band_POV03"}, // bass_singer behind
        [29] = {"flr_near_rt04"}, // bass_guitar near
        [31] = {"band_POV03"}, // bass_guitar behind
    }},
    {"small2", {
        [0] = {"flr_far_rt01", "balcony_lft01", "flr_far_rt02", "balcony_lft02"}, // all far
        [1] = {"flr_near_rt01", "solo", "flr_near_rt02_zoom out", "singer01"}, // all near
        [3] = {"band_POV01", "band_POV02"}, // all behind
        [5] = {"flr_near_rt04", "flr_near_rt03", "flr_far_lft02", "flr_far_rt01"}, // guitar near
        [6] = {"flr_near_lft03", "flr_near_rt01", "flr_near_rt02_zoom out", "solo"}, // guitar close
        [7] = {"band_POV03", "band_POV01"}, // guitar behind
        [9] = {"singer01", "flr_far_lft02", "flr_near_rt02_zoom out", "solo"}, // singer near
        [10] = {"singer01"}, // singer close
        [11] = {"band_POV01"}, // singer behind
        [13] = {"flr_far_rt01"}, // bass near
        [17] = {"solo", "flr_near_rt02_zoom out"}, // drums near
        [23] = {"band_POV01"}, // guitar_singer behind
        [27] = {"band_POV01"}, // bass_singer behind
        [31] = {"band_POV01"}, // bass_guitar behind
    }},
    {"big", {
        [0] = {"balcony_rt02", "balcony_rt03", "balcony_lft03", "balcony_lft02"}, // all far
        [3] = {"band_POV02", "band_POV03"}, // all behind
        [5] = {"SOLO_FAR02", "SOLO_FAR01", "flr_near_rt02", "flr_near_lft_04"}, // guitar near
        [6] = {"SOLO_NEAR02", "SOLO_NEAR01", "flr_near_rt03", "flr_near_rt01"}, // guitar close
        [7] = {"band_POV01", "band_POV02"}, // guitar behind
        [11] = {"band_POV03"}, // singer behind
        [17] = {"flr_near_rt01"}, // drums near
        [21] = {"flr_far_lft01_zoom"}, // guitar_singer near
    }},
    {"theatre", {
        [0] = {"balcony_rt03", "flr_far_rt02.shot", "balcony_lft03", "flr_far_lft04"}, // all far
        [4] = {"flr_far_rt3.shot"}, // guitar far
        [5] = {"SOLO_FAR02", "flr_near_rt04", "flr_near_rt03", "flr_near_lft02"}, // guitar near
        [6] = {"SOLO_NEAR01"}, // guitar close
        [7] = {"band_POV01"}, // guitar behind
        [21] = {"flr_far_lft02"}, // guitar_singer near
    }},
    {"fest", {
        [0] = {"flr_far_rt02", "flr_far_lft01_zom", "balcony_lft03", "flr_far_lft01"}, // all far
        [1] = {"flr_near_lft02back"}, // all near
        [4] = {"flr_far_rt03", "flr_far_lft04", "flr_far_lft03"}, // guitar far
        [5] = {"SOLO_FAR01", "flr_near_rt04", "flr_near_rt03", "flr_near_rt01"}, // guitar near
        [6] = {"SOLO_NEAR01"}, // guitar close
        [7] = {"band_POV02"}, // guitar behind
        [9] = {"flr_near_lft02back"}, // singer near
        [13] = {"flr_near_lft02back"}, // bass near
        [21] = {"flr_far_rt4"}, // guitar_singer near
        [25] = {"flr_far_rt4"}, // bass_singer near
        [29] = {"flr_far_rt4"}, // bass_guitar near
    }},
    {"arena", {
        [0] = {"balcony_lft04_crazy", "flr_far_rt03", "balcony_rt03.shot", "flr_far_rt04"}, // all far
        [1] = {"flr_near_rt02_singer", "flr_near_lft04"}, // all near
        [3] = {"band_POV02", "band_POV01"}, // all behind
        [5] = {"flr_near_rt03", "flr_near_rt02", "flr_near_lft_2_bass", "flr_near_lft03"}, // guitar near
        [6] = {"SOLO_NEAR03.shot", "SOLO_NEAR02", "SOLO_NEAR01"}, // guitar close
        [9] = {"flr_near_rt02_singer"}, // singer near
        [13] = {"flr_near_rt01xbass.shot"}, // bass near
    }},
    {"stone", {
        [0] = {"balcony_lft02", "flr_far_rt03_zoom", "balcony_rt05", "balcony_lft06"}, // all far
        [1] = {"singer01"}, // all near
        [3] = {"band_POV03", "band_POV01", "band_POV02"}, // all behind
        [5] = {"SOLO_FAR02", "flr_near_rt04.shot", "flr_near_rt03", "flr_near_rt02"}, // guitar near
        [6] = {"SOLO_NEAR02", "SOLO_NEAR01"}, // guitar close
        [7] = {"band_POV01", "band_POV02"}, // guitar behind
        [9] = {"singer01", "singer01"}, // singer near
        [23] = {"band_POV03"}, // guitar_singer behind
    }},
};
