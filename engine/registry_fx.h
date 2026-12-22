#pragma once
#include "fx.h"
#include "initlist.h"
namespace fxs {   // keeps helper names apart from the instruments
#include "fx/dynamics.h"
#include "fx/eq.h"
#include "fx/reverb.h"
#include "fx/delays.h"
#include "fx/color.h"
#include "fx/modfx.h"
#include "fx/pitch.h"
#include "fx/space.h"
#include "fx/util.h"
#include "fx/meters.h"
static Fx* makeEffect(int t){ switch(t){
  case 10:return new Comp(); case 11:return new Limiter(); case 12:return new Gate(); case 13:return new DeEss(); case 14:return new MBComp(); case 15:return new BusComp(); case 16:return new Transient(); case 17:return new DynEq();
  case 20:return new Eq(); case 21:return new LinEq(); case 22:return new CFilter(); case 23:return new Speaker(); case 24:return new MatchEq();
  case 30:return new Reverb(); case 31:return new ConvRev(); case 32:return new Delay(); case 33:return new TapeDelay(); case 34:return new Shimmer();
  case 40:return new Satur(); case 41:return new Crush();
  case 50:return new Chorus(); case 51:return new Flanger(); case 52:return new Phaser(); case 53:return new AmpMod(0); case 54:return new AmpMod(1); case 55:return new AmpMod(2); case 56:return new FreqShift();
  case 60:return new PitchShift(); case 61:return new Vocoder(); case 62:return new Granular(); case 63:return new Doppler();
  case 70:return new Width(); case 71:return new SigGen(); case 72:return new LoudMeter(); case 73:return new Spectrum(); case 74:return new Phase(); case 75:return new Tuner(); case 76:return new RefPlay();
  default: return 0; } }
}
using fxs::makeEffect;
