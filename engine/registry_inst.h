#pragma once
#include "fx/inst_synth.h"
#include "fx/inst_sample.h"
#include "fx/inst_keys.h"
static Fx* makeInst(int t){ switch(t){ case 100:return new Synth(false); case 101:return new Sampler(); case 102:return new Drums(); case 103:return new FM6(); case 104:return new Synth(true); case 105:return new Granular(); case 106:return new EPiano(); case 107:return new Organ(); default: return 0; } }
