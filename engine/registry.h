// Effect type numbers. Must match `type` in the TypeScript descriptors.
// Ranges: 0-9 core, 10-99 effects (registry_fx.h), 100-149 instruments (registry_inst.h)
#pragma once
#include "fx/trim.h"
#include "fx/jsfx.h"
#include "registry_fx.h"
#include "registry_inst.h"
static Fx* makeFx(int t){ if(t==1)return new Trim(); if(t==2)return new TestDelay(); if(t==5||t==6)return new JsFx(); if(t>=100)return makeInst(t); return makeEffect(t); }
