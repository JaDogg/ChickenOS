# enaga (vendored)

Only the C header `include/enaga/dsp.h` (with `dsp/math.h`) and `runtime/dsp/` (oscillator, filter,
envelope, dynamics (compressor), buffer) are kept. The rest of enaga (effects, sample player, wavetable,
FIR, limiter, bitcrusher, C++ headers, UI toolkit) was removed because ChickenOS does not use it: restore it
from git history if needed.
