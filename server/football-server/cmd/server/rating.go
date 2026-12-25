package main

import "math"

func calibrated(raw, offset float64) int { return int(clip(math.Floor(raw + offset + .5))) }
func rating(pos string, d []float64) int { return calibrated(roleScore(pos, d), 0) }
func roleScore(pos string, D []float64) float64 {
	FIN := 0.26*D[0] + 0.16*D[2] + 0.14*D[3] + 0.14*D[22] + 0.12*D[23] + 0.10*D[9] + 0.08*D[20]
	RNG := 0.35*D[8] + 0.25*D[5] + 0.20*D[3] + 0.10*D[6] + 0.10*D[181]
	AER := 0.28*D[12] + 0.22*D[13] + 0.22*D[82] + 0.16*D[116] + 0.12*D[84]
	CRE := 0.28*D[28] + 0.22*D[40] + 0.18*D[29] + 0.16*D[37] + 0.16*D[41]
	PAS := 0.30*D[24] + 0.22*D[25] + 0.18*D[30] + 0.15*D[39] + 0.15*D[44]
	CRO := 0.30*D[35] + 0.25*D[32] + 0.25*D[33] + 0.20*D[34]
	CAR := 0.22*D[48] + 0.20*D[51] + 0.20*D[54] + 0.16*D[59] + 0.12*D[53] + 0.10*D[65]
	DUE := 0.28*D[100] + 0.22*D[101] + 0.18*D[103] + 0.18*D[85] + 0.14*D[124]
	REA := 0.30*D[106] + 0.24*D[107] + 0.20*D[108] + 0.14*D[113] + 0.12*D[154]
	MAR := 0.28*D[110] + 0.24*D[111] + 0.18*D[112] + 0.16*D[126] + 0.14*D[120]
	PRS := 0.28*D[125] + 0.24*D[90] + 0.20*D[114] + 0.16*D[76] + 0.12*D[127]
	PHY := 0.25*D[74] + 0.22*D[72] + 0.20*D[89] + 0.18*D[86] + 0.15*D[78]
	MEN := 0.24*D[157] + 0.22*D[167] + 0.20*D[158] + 0.18*D[160] + 0.16*D[165]
	GKP := 0.12*D[194] + 0.10*D[191] + 0.16*D[188] + 0.06*D[196] + 0.12*D[199] + 0.10*D[202] + 0.10*D[208] + 0.08*D[228] + 0.06*D[229] + 0.05*D[230] + 0.05*D[231]
	FPW := 0.30*D[216] + 0.22*D[217] + 0.22*D[218] + 0.26*D[219]
	DAW := 0.26*D[220] + 0.26*D[221] + 0.26*D[222] + 0.22*D[223]
	DEN := 0.26*D[224] + 0.24*D[225] + 0.28*D[226] + 0.22*D[227]
	switch pos {
	case "GK":
		return (GKP*72 + PAS*12 + CRE*5 + AER*3 + MEN*4 + FPW*3 + DAW*1) / 100
	case "CB":
		return (DUE*19 + REA*14 + MAR*12 + AER*12 + PAS*6 + PHY*7 + PRS*3 + MEN*4 + CAR*2 + CRO*1 + FPW*4 + DAW*10 + DEN*6) / 100
	case "LB", "RB":
		return (DUE*14 + MAR*10 + REA*10 + CRO*11 + PHY*11 + PAS*8 + PRS*6 + CAR*7 + AER*3 + MEN*3 + FPW*4 + DAW*7 + DEN*6) / 100
	case "LWB", "RWB":
		return (CRO*15 + PHY*14 + DUE*12 + PRS*8 + REA*8 + CAR*9 + PAS*8 + MAR*6 + AER*3 + MEN*2 + FPW*5 + DAW*5 + DEN*5) / 100
	case "DMF":
		return (DUE*16 + REA*16 + PAS*13 + MAR*9 + CRE*8 + PHY*7 + PRS*5 + AER*3 + CAR*2 + MEN*1 + FPW*5 + DAW*9 + DEN*6) / 100
	case "CMF":
		return (PAS*20 + CRE*16 + CAR*12 + DUE*9 + REA*8 + PHY*7 + MAR*3 + PRS*4 + FIN*3 + CRO*2 + RNG*1 + FPW*5 + DAW*5 + DEN*5) / 100
	case "AMF":
		return (CRE*27 + PAS*18 + CAR*16 + FIN*12 + CRO*6 + RNG*4 + PRS*2 + DUE*1 + REA*1 + PHY*3 + FPW*4 + DAW*3 + DEN*3) / 100
	case "LMF", "RMF":
		return (CRO*20 + CAR*16 + PAS*13 + PHY*11 + CRE*10 + PRS*6 + DUE*4 + REA*3 + MAR*2 + FIN*2 + MEN*1 + FPW*4 + DAW*4 + DEN*4) / 100
	case "LWF", "RWF":
		return (CAR*22 + CRO*18 + FIN*15 + PHY*11 + CRE*10 + PAS*8 + PRS*4 + DUE*1 + REA*1 + MEN*1 + FPW*3 + DAW*2 + DEN*4) / 100
	case "SS":
		return (FIN*30 + CRE*20 + CAR*14 + PHY*8 + PAS*8 + RNG*5 + CRO*4 + PRS*2 + AER*1 + FPW*4 + DAW*2 + DEN*2) / 100
	case "CF":
		return (FIN*34 + AER*13 + PHY*11 + CAR*10 + PAS*8 + CRE*7 + RNG*5 + PRS*3 + FPW*5 + DAW*1 + DEN*3) / 100
	}
	return 0
}
