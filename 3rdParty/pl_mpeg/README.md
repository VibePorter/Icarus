# pl_mpeg

MPEG-1 decoder in one header, from commit c871f2be022ece7ef4f64230b4fb8e1fb9eb6023 of
https://github.com/phoboslab/pl_mpeg, MIT (the header names the license, LICENSE has its text).

Changed for the videos of the game. The changes are marked with "Icarus:".

* `plm_video_set_intra_dc_bits`: intra DC coefficients of up to 11 bits. MPEG-1 allows 8, the videos use 11.
* Repeated sequence headers replace the quantization matrices. The videos change them on the way.
* The last reference frame is also returned when the stream ends with B frames.
