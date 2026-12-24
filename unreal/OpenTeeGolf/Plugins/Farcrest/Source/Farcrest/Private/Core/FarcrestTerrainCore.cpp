// Copyright the OpenTeeGolf authors. MPL-2.0 (unreal/LICENSING.md).

#include "FarcrestTerrainCore.h"

#include <algorithm>
#include <cmath>

namespace FarcrestCore
{
	namespace
	{
		const float FcPi = 3.14159265358979f;
		const float FcSqrt2 = 1.41421356f;

		inline uint32_t HashU(uint32_t X)
		{
			X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16;
			return X;
		}

		struct FRng
		{
			uint32_t S;
			explicit FRng(uint32_t Seed) : S(HashU(Seed * 747796405u + 2891336453u) | 1u) {}
			uint32_t U() { S ^= S << 13; S ^= S >> 17; S ^= S << 5; return S; }
			float F() { return static_cast<float>(U() >> 8) * (1.0f / 16777216.0f); }
			float R(float A, float B) { return A + (B - A) * F(); }
			int32_t I(int32_t A, int32_t B) { return A + static_cast<int32_t>(F() * static_cast<float>(B - A + 1)); }
		};

		inline float Clamp01(float V) { return V < 0.0f ? 0.0f : (V > 1.0f ? 1.0f : V); }
		inline float Lerp(float A, float B, float T) { return A + (B - A) * T; }
		inline float SmoothStep(float E0, float E1, float V)
		{
			const float T = Clamp01((V - E0) / (E1 - E0));
			return T * T * (3.0f - 2.0f * T);
		}

		struct FGradTable
		{
			float G[32][2];
			FGradTable()
			{
				for (int32_t I = 0; I < 32; ++I)
				{
					const float A = (static_cast<float>(I) + 0.5f) * (2.0f * FcPi / 32.0f);
					G[I][0] = std::cos(A);
					G[I][1] = std::sin(A);
				}
			}
		};

		inline float GradDot(int32_t IX, int32_t IY, uint32_t Seed, float FX, float FY)
		{
			static const FGradTable Table;
			const uint32_t H = HashU(static_cast<uint32_t>(IX) * 0x9E3779B1u ^ HashU(static_cast<uint32_t>(IY) * 0x85EBCA77u ^ Seed));
			const float* G = Table.G[H & 31u];
			return G[0] * FX + G[1] * FY;
		}

		inline float Fade(float T) { return T * T * T * (T * (T * 6.0f - 15.0f) + 10.0f); }

		float Ridged(float X, float Y, int32_t Octaves, uint32_t Seed)
		{
			float Sum = 0.0f, Amp = 0.5f, Weight = 1.0f, Norm = 0.0f;
			for (int32_t O = 0; O < Octaves; ++O)
			{
				float V = 1.0f - std::fabs(Noise2D(X, Y, Seed + static_cast<uint32_t>(O) * 131u));
				V *= V;
				V *= Weight;
				Weight = Clamp01(V * 2.0f);
				Sum += V * Amp;
				Norm += Amp;
				X = X * 2.07f + 3.1f;
				Y = Y * 2.07f - 1.7f;
				Amp *= 0.5f;
			}
			return Sum / Norm;
		}

		// ---------------------------------------------------------------------------------------
		// Shape: where the mountain is and how strongly it is pushed up.

		struct FMassif { float X, Y, R, A; };

		struct FShape
		{
			EBiome Biome = EBiome::Alpine;
			uint32_t Seed = 0;
			std::vector<FMassif> Massifs;
			float WarpAmp = 0.12f;
			float WarpFreq = 1.6f;
			float RidgeFreq = 2.6f;
			float RidgeMix = 0.6f;
			float SlopeVar = 1.0f;
			// Volcano
			float CraterR = 0.07f;
			float CraterDepth = 0.12f;
			float BreachAngle = 0.0f;
			float BreachAmount = 0.0f;

			void Warp(float& X, float& Y) const
			{
				const float WX = X + WarpAmp * Noise2D(X * WarpFreq + 11.3f, Y * WarpFreq - 4.1f, Seed ^ 0xA1u)
					+ WarpAmp * 0.35f * Noise2D(X * WarpFreq * 3.1f - 2.0f, Y * WarpFreq * 3.1f + 9.0f, Seed ^ 0xA7u);
				const float WY = Y + WarpAmp * Noise2D(X * WarpFreq - 7.7f, Y * WarpFreq + 2.9f, Seed ^ 0xB2u)
					+ WarpAmp * 0.35f * Noise2D(X * WarpFreq * 3.1f + 5.0f, Y * WarpFreq * 3.1f - 6.0f, Seed ^ 0xB9u);
				X = WX; Y = WY;
			}

			/** 0 outside the footprint, rising to about 1 at the main summits. X, Y in -1..1. */
			float Base(float X, float Y) const
			{
				const float Edge = std::max(std::fabs(X), std::fabs(Y));
				if (Edge >= 0.97f)
				{
					return 0.0f;
				}
				float WX = X, WY = Y;
				Warp(WX, WY);
				float Sum = 0.0f;
				for (const FMassif& M : Massifs)
				{
					const float DX = WX - M.X, DY = WY - M.Y;
					const float T = (DX * DX + DY * DY) / (M.R * M.R);
					if (T < 1.0f)
					{
						const float G = 1.0f - T;
						Sum += M.A * G * G;
					}
				}
				return Sum * SmoothStep(0.97f, 0.80f, Edge);
			}

			float Uplift(float X, float Y) const
			{
				const float B = Base(X, Y);
				if (B <= 0.0f)
				{
					return 0.0f;
				}
				float WX = X, WY = Y;
				Warp(WX, WY);
				const float Rg = Ridged(WX * RidgeFreq + 17.0f, WY * RidgeFreq + 5.0f, 4, Seed ^ 0xC3u);
				const float Lo = 0.5f + 0.5f * Noise2D(X * 1.3f - 3.0f, Y * 1.3f + 8.0f, Seed ^ 0xD4u);
				return std::pow(B, 0.85f) * ((1.0f - RidgeMix) + RidgeMix * Rg * 1.6f) * (0.75f + 0.5f * Lo);
			}

			float Hardness(float X, float Y) const
			{
				return std::exp(0.55f * Noise2D(X * 3.3f + 1.0f, Y * 3.3f - 2.0f, Seed ^ 0xE5u)
					+ 0.3f * Noise2D(X * 9.0f, Y * 9.0f, Seed ^ 0xE6u));
			}

			/** Relative strength of the rock: multiplies the steepest slope the surface can hold. Bands of cliffs and benches. */
			float SlopeLimit(float X, float Y) const
			{
				const float A = Fbm2D(X * 5.0f + 3.0f, Y * 5.0f - 6.0f, 3, Seed ^ 0xF1u);
				const float B = Ridged(X * 13.0f - 2.0f, Y * 13.0f + 4.0f, 3, Seed ^ 0xF2u);
				return std::exp(0.55f * A * SlopeVar) * (1.0f + SlopeVar * 0.7f * (B - 0.4f));
			}

			/** Stratovolcano initial surface, 0..1. */
			float Cone(float X, float Y) const
			{
				const float Edge = std::max(std::fabs(X), std::fabs(Y));
				float Total = 0.0f;
				for (size_t Index = 0; Index < Massifs.size(); ++Index)
				{
					const FMassif& M = Massifs[Index];
					float WX = X, WY = Y;
					Warp(WX, WY);
					const float DX = WX - M.X, DY = WY - M.Y;
					const float Rad = std::sqrt(DX * DX + DY * DY) / M.R;
					if (Rad >= 1.0f)
					{
						continue;
					}
					const float Ang = std::atan2(DY, DX);
					// Lava flow ribs: long radial ridges that fade towards the foot.
					const float Ribs = Ridged(Ang * 2.2f + 40.0f * static_cast<float>(Index), Rad * 1.2f, 3, Seed ^ 0x51u) - 0.35f;
					float H = std::pow(1.0f - Rad, 2.3f) + 0.25f * (1.0f - Rad) * (1.0f - Rad) * Rad * 4.0f * Ribs * 0.35f;
					const float Cr = CraterR * (Index == 0 ? 1.0f : 1.6f);
					if (Rad < Cr * 1.6f)
					{
						const float Rim = std::pow(1.0f - Cr, 2.3f);
						float Breach = 0.0f;
						if (BreachAmount > 0.0f && Index == 0)
						{
							const float DA = std::cos(Ang - BreachAngle);
							Breach = BreachAmount * SmoothStep(0.3f, 1.0f, DA);
						}
						if (Rad < Cr)
						{
							const float T = Rad / Cr;
							const float Depth = CraterDepth * (Index == 0 ? 1.0f : 0.6f);
							H = Rim - Depth * (1.0f - T * T) * (1.0f - T * T);
						}
						H *= 1.0f - 0.3f * Breach * SmoothStep(Cr * 1.6f, Cr * 0.6f, Rad);
					}
					Total = std::max(Total, H * M.A);
				}
				return Total * SmoothStep(0.97f, 0.80f, Edge);
			}
		};

		FShape MakeShape(const FParams& P)
		{
			FShape S;
			S.Biome = P.Biome;
			S.Seed = HashU(static_cast<uint32_t>(P.Seed) * 2654435761u + static_cast<uint32_t>(P.Biome) * 977u);
			FRng Rng(S.Seed ^ 0x1234u);

			if (P.Biome == EBiome::Volcanic)
			{
				S.WarpAmp = 0.035f;
				S.WarpFreq = 2.2f;
				S.Massifs.push_back({ Rng.R(-0.08f, 0.08f), Rng.R(-0.08f, 0.08f), Rng.R(0.80f, 0.88f), 1.0f });
				const int32_t Side = P.Summits > 0 ? P.Summits - 1 : Rng.I(0, 2);
				for (int32_t I = 0; I < Side; ++I)
				{
					const float A = Rng.R(0.0f, 2.0f * FcPi);
					const float D = Rng.R(0.28f, 0.5f);
					S.Massifs.push_back({ std::cos(A) * D, std::sin(A) * D, Rng.R(0.16f, 0.26f), Rng.R(0.22f, 0.4f) });
				}
				S.CraterR = Rng.R(0.05f, 0.10f);
				S.CraterDepth = Rng.R(0.06f, 0.14f);
				S.BreachAngle = Rng.R(0.0f, 2.0f * FcPi);
				S.BreachAmount = Rng.F() < 0.5f ? Rng.R(0.4f, 1.0f) : 0.0f;
				return S;
			}

			int32_t Count = P.Summits;
			float SpineLen = 0.3f;
			float RMin = 0.42f, RMax = 0.56f;
			switch (P.Biome)
			{
			case EBiome::Alpine:
			case EBiome::Arctic:
				if (Count <= 0) { Count = Rng.I(2, 4); }
				SpineLen = 0.34f; RMin = 0.40f; RMax = 0.55f;
				S.RidgeMix = 0.65f; S.RidgeFreq = Rng.R(2.2f, 3.2f); S.WarpAmp = 0.14f;
				break;
			case EBiome::Forest:
				if (Count <= 0) { Count = Rng.I(3, 5); }
				SpineLen = 0.40f; RMin = 0.40f; RMax = 0.52f;
				S.RidgeMix = 0.45f; S.RidgeFreq = Rng.R(1.8f, 2.6f); S.WarpAmp = 0.16f;
				break;
			case EBiome::Hills:
				if (Count <= 0) { Count = Rng.I(4, 6); }
				SpineLen = 0.42f; RMin = 0.36f; RMax = 0.5f;
				S.RidgeMix = 0.25f; S.RidgeFreq = Rng.R(1.4f, 2.0f); S.WarpAmp = 0.18f;
				break;
			case EBiome::Desert:
			default:
				if (Count <= 0) { Count = Rng.I(2, 4); }
				SpineLen = 0.36f; RMin = 0.36f; RMax = 0.52f;
				S.RidgeMix = 0.35f; S.RidgeFreq = Rng.R(1.6f, 2.4f); S.WarpAmp = 0.2f;
				break;
			}

			const float SpineAngle = Rng.R(-0.5f, 0.5f);
			const float CA = std::cos(SpineAngle), SA = std::sin(SpineAngle);
			for (int32_t I = 0; I < Count; ++I)
			{
				const float T = Count > 1 ? (static_cast<float>(I) / static_cast<float>(Count - 1)) * 2.0f - 1.0f : 0.0f;
				const float AX = T * SpineLen + Rng.R(-0.06f, 0.06f);
				const float AY = Rng.R(-0.14f, 0.14f);
				const float Fall = 1.0f - 0.25f * std::fabs(T);
				S.Massifs.push_back({ AX * CA - AY * SA, AX * SA + AY * CA, Rng.R(RMin, RMax), Rng.R(0.62f, 1.0f) * Fall });
			}
			// Foothill shoulders.
			const int32_t Shoulders = Rng.I(2, 4);
			for (int32_t I = 0; I < Shoulders; ++I)
			{
				const float A = Rng.R(0.0f, 2.0f * FcPi);
				const float D = Rng.R(0.35f, 0.6f);
				S.Massifs.push_back({ std::cos(A) * D, std::sin(A) * D * 0.8f, Rng.R(0.22f, 0.32f), Rng.R(0.15f, 0.35f) });
			}
			return S;
		}

		// ---------------------------------------------------------------------------------------
		// Flow routing and stream power erosion.

		struct FFlow
		{
			std::vector<int32_t> Rec;
			std::vector<int32_t> Order;
			std::vector<int32_t> DonorStart;
			std::vector<int32_t> Donors;
			std::vector<float> Area;
		};

		void Route(int32_t N, const std::vector<float>& H, const std::vector<uint8_t>& Fixed, FFlow& W)
		{
			const int32_t NN = N * N;
			W.Rec.assign(static_cast<size_t>(NN), -1);
			const int32_t Off[8] = { 1, -1, N, -N, N + 1, N - 1, -N + 1, -N - 1 };
			const float Inv[8] = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f / FcSqrt2, 1.0f / FcSqrt2, 1.0f / FcSqrt2, 1.0f / FcSqrt2 };
			for (int32_t Y = 1; Y < N - 1; ++Y)
			{
				for (int32_t X = 1; X < N - 1; ++X)
				{
					const int32_t I = Y * N + X;
					if (Fixed[static_cast<size_t>(I)])
					{
						continue;
					}
					float Best = 0.0f;
					int32_t R = -1;
					const float HI = H[static_cast<size_t>(I)];
					for (int32_t K = 0; K < 8; ++K)
					{
						const int32_t J = I + Off[K];
						const float Sl = (HI - H[static_cast<size_t>(J)]) * Inv[K];
						if (Sl > Best) { Best = Sl; R = J; }
					}
					W.Rec[static_cast<size_t>(I)] = R;
				}
			}
			W.DonorStart.assign(static_cast<size_t>(NN) + 1, 0);
			for (int32_t I = 0; I < NN; ++I)
			{
				const int32_t R = W.Rec[static_cast<size_t>(I)];
				if (R >= 0) { W.DonorStart[static_cast<size_t>(R) + 1]++; }
			}
			for (int32_t I = 0; I < NN; ++I)
			{
				W.DonorStart[static_cast<size_t>(I) + 1] += W.DonorStart[static_cast<size_t>(I)];
			}
			W.Donors.resize(static_cast<size_t>(NN));
			{
				std::vector<int32_t> Fill(W.DonorStart.begin(), W.DonorStart.end() - 1);
				for (int32_t I = 0; I < NN; ++I)
				{
					const int32_t R = W.Rec[static_cast<size_t>(I)];
					if (R >= 0) { W.Donors[static_cast<size_t>(Fill[static_cast<size_t>(R)]++)] = I; }
				}
			}
			W.Order.clear();
			W.Order.reserve(static_cast<size_t>(NN));
			for (int32_t I = 0; I < NN; ++I)
			{
				if (W.Rec[static_cast<size_t>(I)] < 0) { W.Order.push_back(I); }
			}
			for (size_t Head = 0; Head < W.Order.size(); ++Head)
			{
				const int32_t I = W.Order[Head];
				for (int32_t D = W.DonorStart[static_cast<size_t>(I)]; D < W.DonorStart[static_cast<size_t>(I) + 1]; ++D)
				{
					W.Order.push_back(W.Donors[static_cast<size_t>(D)]);
				}
			}
			W.Area.assign(static_cast<size_t>(NN), 1.0f);
			for (size_t Idx = W.Order.size(); Idx-- > 0;)
			{
				const int32_t I = W.Order[Idx];
				const int32_t R = W.Rec[static_cast<size_t>(I)];
				if (R >= 0) { W.Area[static_cast<size_t>(R)] += W.Area[static_cast<size_t>(I)]; }
			}
		}

		struct FFluvial
		{
			float M = 0.45f;
			float MaxSlope = 1.2f;
			float Diffusion = 0.0f;
			float Dt = 20.0f;
			int32_t Iterations = 100;
			/** Slope limit multiplier at the base; rises to 1 at RefHeight. Gives gentle foothills under steep summits. */
			float LowSlopeFactor = 1.0f;
			float RefHeight = 1.0f;
		};

		void StreamPower(int32_t N, float Cell, std::vector<float>& H, const std::vector<float>& U,
			const std::vector<float>& K, const std::vector<float>& SlopeLim, const std::vector<uint8_t>& Fixed, const FFluvial& Cfg, FFlow& W)
		{
			const int32_t NN = N * N;
			const float CellArea = Cell * Cell;
			std::vector<float> Tmp;
			for (int32_t It = 0; It < Cfg.Iterations; ++It)
			{
				Route(N, H, Fixed, W);
				for (int32_t Idx = 0; Idx < NN; ++Idx)
				{
					const int32_t I = W.Order[static_cast<size_t>(Idx)];
					if (Fixed[static_cast<size_t>(I)])
					{
						continue;
					}
					const int32_t R = W.Rec[static_cast<size_t>(I)];
					float& HI = H[static_cast<size_t>(I)];
					if (R < 0)
					{
						// Pit: fill to just above the lowest neighbour.
						const int32_t Off[4] = { 1, -1, N, -N };
						float Low = 1.0e30f;
						for (int32_t Q = 0; Q < 4; ++Q) { Low = std::min(Low, H[static_cast<size_t>(I + Off[Q])]); }
						HI = std::max(HI, Low + 0.002f * Cell) + U[static_cast<size_t>(I)] * Cfg.Dt;
						continue;
					}
					const int32_t Delta = I > R ? I - R : R - I;
					const float Dist = (Delta == 1 || Delta == N) ? Cell : Cell * FcSqrt2;
					const float F = K[static_cast<size_t>(I)] * std::pow(W.Area[static_cast<size_t>(I)] * CellArea, Cfg.M) * Cfg.Dt / Dist;
					const float HR = H[static_cast<size_t>(R)];
					float HN = (HI + U[static_cast<size_t>(I)] * Cfg.Dt + F * HR) / (1.0f + F);
					const float Limit = HR + Cfg.MaxSlope * SlopeLim[static_cast<size_t>(I)] * Lerp(Cfg.LowSlopeFactor, 1.0f, Clamp01(HR / Cfg.RefHeight)) * Dist;
					if (HN > Limit) { HN = Limit; }
					HI = HN;
				}
				if (Cfg.Diffusion > 0.0f)
				{
					Tmp = H;
					for (int32_t Y = 1; Y < N - 1; ++Y)
					{
						for (int32_t X = 1; X < N - 1; ++X)
						{
							const size_t I = static_cast<size_t>(Y * N + X);
							if (Fixed[I]) { continue; }
							const float Lap = Tmp[I - 1] + Tmp[I + 1] + Tmp[I - static_cast<size_t>(N)] + Tmp[I + static_cast<size_t>(N)] - 4.0f * Tmp[I];
							H[I] = Tmp[I] + Cfg.Diffusion * Lap;
						}
					}
				}
			}
		}

		inline float SampleClamped(const std::vector<float>& V, int32_t N, int32_t X, int32_t Y)
		{
			X = X < 0 ? 0 : (X >= N ? N - 1 : X);
			Y = Y < 0 ? 0 : (Y >= N ? N - 1 : Y);
			return V[static_cast<size_t>(Y * N + X)];
		}

		inline float CatmullRom(float A, float B, float C, float D, float T)
		{
			return B + 0.5f * T * (C - A + T * (2.0f * A - 5.0f * B + 4.0f * C - D + T * (3.0f * (B - C) + D - A)));
		}

		float SampleCubic(const std::vector<float>& V, int32_t N, float X, float Y)
		{
			const float FX = std::floor(X), FY = std::floor(Y);
			const int32_t IX = static_cast<int32_t>(FX), IY = static_cast<int32_t>(FY);
			const float TX = X - FX, TY = Y - FY;
			float Rows[4];
			for (int32_t R = 0; R < 4; ++R)
			{
				const int32_t YY = IY - 1 + R;
				Rows[R] = CatmullRom(SampleClamped(V, N, IX - 1, YY), SampleClamped(V, N, IX, YY),
					SampleClamped(V, N, IX + 1, YY), SampleClamped(V, N, IX + 2, YY), TX);
			}
			return CatmullRom(Rows[0], Rows[1], Rows[2], Rows[3], TY);
		}

		/** Doubles the resolution. A small coordinate jitter hides the eight flow directions of the coarse grid. */
		void Upsample(const std::vector<float>& Src, int32_t SrcN, std::vector<float>& Dst, float Jitter, uint32_t Seed)
		{
			const int32_t N = SrcN * 2;
			Dst.resize(static_cast<size_t>(N) * static_cast<size_t>(N));
			for (int32_t Y = 0; Y < N; ++Y)
			{
				for (int32_t X = 0; X < N; ++X)
				{
					float SX = (static_cast<float>(X) + 0.5f) * 0.5f - 0.5f;
					float SY = (static_cast<float>(Y) + 0.5f) * 0.5f - 0.5f;
					const float NX = static_cast<float>(X) * 0.11f, NY = static_cast<float>(Y) * 0.11f;
					SX += Jitter * Noise2D(NX, NY, Seed);
					SY += Jitter * Noise2D(NX + 31.0f, NY - 17.0f, Seed ^ 0x77u);
					Dst[static_cast<size_t>(Y * N + X)] = SampleCubic(Src, SrcN, SX, SY);
				}
			}
		}

		// ---------------------------------------------------------------------------------------
		// Droplet erosion (fine gullies, sediment fans). Heights are in cell units while it runs.

		struct FDroplets
		{
			int32_t Count = 300000;
			int32_t MaxLife = 48;
			int32_t Radius = 2;
			float Inertia = 0.08f;
			float Capacity = 1.0f;
			float MinCapacity = 0.004f;
			float ErodeSpeed = 0.3f;
			float DepositSpeed = 0.2f;
			float Evaporate = 0.015f;
			float Gravity = 4.0f;
		};

		void RunDroplets(int32_t N, std::vector<float>& H, const std::vector<uint8_t>& Fixed, const std::vector<float>* Erodibility,
			const FDroplets& Cfg, uint32_t Seed, std::vector<float>& Deposit, std::vector<float>& Trace)
		{
			FRng Rng(Seed);
			std::vector<int32_t> BrushOff;
			std::vector<float> BrushW;
			{
				float Sum = 0.0f;
				for (int32_t BY = -Cfg.Radius; BY <= Cfg.Radius; ++BY)
				{
					for (int32_t BX = -Cfg.Radius; BX <= Cfg.Radius; ++BX)
					{
						const float D = std::sqrt(static_cast<float>(BX * BX + BY * BY));
						const float Wt = static_cast<float>(Cfg.Radius) + 0.5f - D;
						if (Wt > 0.0f)
						{
							BrushOff.push_back(BY * N + BX);
							BrushW.push_back(Wt);
							Sum += Wt;
						}
					}
				}
				for (float& Wt : BrushW) { Wt /= Sum; }
			}
			const float Lo = static_cast<float>(Cfg.Radius) + 1.0f;
			const float Hi = static_cast<float>(N - Cfg.Radius) - 2.0f;
			for (int32_t D = 0; D < Cfg.Count; ++D)
			{
				float PX = Rng.R(Lo, Hi), PY = Rng.R(Lo, Hi);
				float DX = 0.0f, DY = 0.0f, Speed = 1.0f, Water = 1.0f, Sediment = 0.0f;
				for (int32_t Life = 0; Life < Cfg.MaxLife; ++Life)
				{
					const int32_t IX = static_cast<int32_t>(PX), IY = static_cast<int32_t>(PY);
					const size_t I = static_cast<size_t>(IY * N + IX);
					if (Fixed[I])
					{
						break;
					}
					const float FU = PX - static_cast<float>(IX), FV = PY - static_cast<float>(IY);
					const float H00 = H[I], H10 = H[I + 1], H01 = H[I + static_cast<size_t>(N)], H11 = H[I + static_cast<size_t>(N) + 1];
					const float GX = (H10 - H00) * (1.0f - FV) + (H11 - H01) * FV;
					const float GY = (H01 - H00) * (1.0f - FU) + (H11 - H10) * FU;
					const float HOld = H00 * (1.0f - FU) * (1.0f - FV) + H10 * FU * (1.0f - FV) + H01 * (1.0f - FU) * FV + H11 * FU * FV;
					DX = DX * Cfg.Inertia - GX * (1.0f - Cfg.Inertia);
					DY = DY * Cfg.Inertia - GY * (1.0f - Cfg.Inertia);
					const float Len = std::sqrt(DX * DX + DY * DY);
					if (Len < 1.0e-6f)
					{
						break;
					}
					DX /= Len; DY /= Len;
					PX += DX; PY += DY;
					if (PX < Lo || PX > Hi || PY < Lo || PY > Hi)
					{
						break;
					}
					const int32_t JX = static_cast<int32_t>(PX), JY = static_cast<int32_t>(PY);
					const size_t J = static_cast<size_t>(JY * N + JX);
					const float JU = PX - static_cast<float>(JX), JV = PY - static_cast<float>(JY);
					const float HNew = H[J] * (1.0f - JU) * (1.0f - JV) + H[J + 1] * JU * (1.0f - JV)
						+ H[J + static_cast<size_t>(N)] * (1.0f - JU) * JV + H[J + static_cast<size_t>(N) + 1] * JU * JV;
					const float DH = HNew - HOld;
					const float Cap = std::min(2.0f, std::max(-DH * Speed * Water * Cfg.Capacity, Cfg.MinCapacity));
					Trace[I] += Water;
					if (Sediment > Cap || DH > 0.0f)
					{
						const float Amount = std::min(0.35f, DH > 0.0f ? std::min(DH, Sediment) : (Sediment - Cap) * Cfg.DepositSpeed);
						Sediment -= Amount;
						const float W00 = (1.0f - FU) * (1.0f - FV), W10 = FU * (1.0f - FV), W01 = (1.0f - FU) * FV, W11 = FU * FV;
						H[I] += Amount * W00; H[I + 1] += Amount * W10;
						H[I + static_cast<size_t>(N)] += Amount * W01; H[I + static_cast<size_t>(N) + 1] += Amount * W11;
						Deposit[I] += Amount * W00; Deposit[I + 1] += Amount * W10;
						Deposit[I + static_cast<size_t>(N)] += Amount * W01; Deposit[I + static_cast<size_t>(N) + 1] += Amount * W11;
					}
					else
					{
						const float Amount = std::min((Cap - Sediment) * Cfg.ErodeSpeed, -DH);
						for (size_t B = 0; B < BrushOff.size(); ++B)
						{
							const size_t Q = static_cast<size_t>(static_cast<int32_t>(I) + BrushOff[B]);
							float Delta = Amount * BrushW[B];
							if (Erodibility) { Delta *= (*Erodibility)[Q]; }
							Delta = std::min(Delta, std::max(0.0f, H[Q] - 0.2f));
							H[Q] -= Delta;
							Deposit[Q] -= Delta * 0.5f;
							Sediment += Delta;
						}
					}
					Speed = std::min(4.0f, std::sqrt(std::max(0.0f, Speed * Speed - DH * Cfg.Gravity)));
					Water *= (1.0f - Cfg.Evaporate);
				}
			}
		}

		/** Talus: material steeper than the repose angle slides to the lowest neighbour. Heights in metres. */
		void Thermal(int32_t N, float Cell, std::vector<float>& H, const std::vector<uint8_t>& Fixed, const std::vector<float>* TalusMap,
			float Talus, int32_t Iterations, std::vector<float>& Deposit)
		{
			const int32_t Off[8] = { 1, -1, N, -N, N + 1, N - 1, -N + 1, -N - 1 };
			const float Dist[8] = { 1.0f, 1.0f, 1.0f, 1.0f, FcSqrt2, FcSqrt2, FcSqrt2, FcSqrt2 };
			for (int32_t It = 0; It < Iterations; ++It)
			{
				// In-place pair relaxation: a transfer of at most half the excess can never overshoot. The sweep direction alternates.
				const bool bForward = (It & 1) == 0;
				for (int32_t YY = 1; YY < N - 1; ++YY)
				{
					const int32_t Y = bForward ? YY : N - 1 - YY;
					for (int32_t XX = 1; XX < N - 1; ++XX)
					{
						const int32_t X = bForward ? XX : N - 1 - XX;
						const int32_t I = Y * N + X;
						if (Fixed[static_cast<size_t>(I)]) { continue; }
						const float T = TalusMap ? (*TalusMap)[static_cast<size_t>(I)] : Talus;
						float BestExcess = 0.0f;
						int32_t BestJ = -1;
						for (int32_t K = 0; K < 8; ++K)
						{
							const int32_t J = I + Off[K];
							const float Excess = (H[static_cast<size_t>(I)] - H[static_cast<size_t>(J)]) - T * Cell * Dist[K];
							if (Excess > BestExcess) { BestExcess = Excess; BestJ = J; }
						}
						if (BestJ >= 0 && !Fixed[static_cast<size_t>(BestJ)])
						{
							const float Move = BestExcess * 0.4f;
							H[static_cast<size_t>(I)] -= Move;
							H[static_cast<size_t>(BestJ)] += Move;
							Deposit[static_cast<size_t>(BestJ)] += Move / Cell;
						}
					}
				}
			}
		}
		void Blur(int32_t N, std::vector<float>& V, int32_t Passes)
		{
			std::vector<float> Tmp(V.size());
			for (int32_t P = 0; P < Passes; ++P)
			{
				for (int32_t Y = 0; Y < N; ++Y)
				{
					for (int32_t X = 0; X < N; ++X)
					{
						Tmp[static_cast<size_t>(Y * N + X)] = 0.25f * SampleClamped(V, N, X - 1, Y) + 0.5f * SampleClamped(V, N, X, Y) + 0.25f * SampleClamped(V, N, X + 1, Y);
					}
				}
				for (int32_t Y = 0; Y < N; ++Y)
				{
					for (int32_t X = 0; X < N; ++X)
					{
						V[static_cast<size_t>(Y * N + X)] = 0.25f * SampleClamped(Tmp, N, X, Y - 1) + 0.5f * SampleClamped(Tmp, N, X, Y) + 0.25f * SampleClamped(Tmp, N, X, Y + 1);
					}
				}
			}
		}

		void ComputeOcclusion(int32_t N, float Cell, const std::vector<float>& H, std::vector<float>& Out)
		{
			Out.resize(H.size());
			const int32_t Steps[9] = { 1, 2, 3, 5, 8, 12, 18, 27, 40 };
			const float Scale = static_cast<float>(N) / 1024.0f;
			const int32_t Dir[8][2] = { {1,0},{-1,0},{0,1},{0,-1},{1,1},{-1,1},{1,-1},{-1,-1} };
			for (int32_t Y = 0; Y < N; ++Y)
			{
				for (int32_t X = 0; X < N; ++X)
				{
					const float H0 = H[static_cast<size_t>(Y * N + X)];
					float Vis = 0.0f;
					for (int32_t D = 0; D < 8; ++D)
					{
						const float DL = (D < 4 ? 1.0f : FcSqrt2) * Cell;
						float MaxTan = 0.0f;
						for (int32_t S = 0; S < 9; ++S)
						{
							const int32_t St = std::max(1, static_cast<int32_t>(static_cast<float>(Steps[S]) * Scale));
							const float T = (SampleClamped(H, N, X + Dir[D][0] * St, Y + Dir[D][1] * St) - H0) / (DL * static_cast<float>(St));
							if (T > MaxTan) { MaxTan = T; }
						}
						Vis += 1.0f - MaxTan / std::sqrt(1.0f + MaxTan * MaxTan);
					}
					Out[static_cast<size_t>(Y * N + X)] = Vis * 0.125f;
				}
			}
		}

		struct FBiomeCfg
		{
			float M = 0.45f;
			float MaxSlope = 1.25f;
			float Diffusion = 0.0f;
			int32_t ItCoarse = 150, ItMid = 50, ItFine = 20;
			float DetailAmp = 0.012f;   // of relief, ridged rock detail added before the fine pass
			float DropletScale = 1.0f;
			float Talus = 1.1f;
			int32_t ThermalIt = 6;
			float LowSlope = 1.0f;      // slope limit factor at the foot of the mountain
			float Breakup = 0.0f;       // buttress / cliff band relief added to steep faces
		};

		FBiomeCfg MakeBiomeCfg(const FParams& P)
		{
			FBiomeCfg C;
			const float Rug = std::max(0.0f, std::min(2.0f, P.Ruggedness));
			switch (P.Biome)
			{
			case EBiome::Alpine:
				C.M = 0.44f; C.MaxSlope = Lerp(0.7f, 1.3f, Rug * 0.5f); C.DetailAmp = 0.014f * Rug; C.Talus = 1.0f; C.ThermalIt = 6; C.LowSlope = 0.5f; C.Breakup = 1.0f * Rug;
				break;
			case EBiome::Arctic:
				C.M = 0.42f; C.MaxSlope = Lerp(0.95f, 1.7f, Rug * 0.5f); C.DetailAmp = 0.016f * Rug; C.Talus = 1.2f; C.ThermalIt = 4; C.DropletScale = 0.5f; C.LowSlope = 0.7f; C.Breakup = 1.2f * Rug;
				break;
			case EBiome::Forest:
				C.M = 0.48f; C.MaxSlope = Lerp(0.5f, 0.9f, Rug * 0.5f); C.Diffusion = 0.04f; C.DetailAmp = 0.004f * Rug; C.Talus = 0.75f; C.ThermalIt = 4; C.LowSlope = 0.6f; C.Breakup = 0.25f * Rug;
				C.ItCoarse = 170;
				break;
			case EBiome::Hills:
				C.M = 0.5f; C.MaxSlope = Lerp(0.24f, 0.5f, Rug * 0.5f); C.Diffusion = 0.12f; C.DetailAmp = 0.002f * Rug; C.Talus = 0.5f; C.ThermalIt = 4;
				C.DropletScale = 0.5f;
				break;
			case EBiome::Desert:
				C.M = 0.5f; C.MaxSlope = 3.0f; C.Diffusion = 0.03f; C.DetailAmp = 0.0f; C.Talus = 0.68f; C.ThermalIt = 30; C.DropletScale = 0.8f;
				break;
			case EBiome::Volcanic:
			default:
				C.M = 0.42f; C.MaxSlope = Lerp(0.5f, 0.75f, Rug * 0.5f); C.DetailAmp = 0.004f * Rug; C.Talus = 0.66f; C.ThermalIt = 8; C.Breakup = 0.3f * Rug;
				C.ItCoarse = 40; C.ItMid = 16; C.ItFine = 8;
				break;
			}
			return C;
		}
	}

	// -------------------------------------------------------------------------------------------

	float Noise2D(float X, float Y, uint32_t Seed)
	{
		const float FX0 = std::floor(X), FY0 = std::floor(Y);
		const int32_t IX = static_cast<int32_t>(FX0), IY = static_cast<int32_t>(FY0);
		const float FX = X - FX0, FY = Y - FY0;
		const float U = Fade(FX), V = Fade(FY);
		const float A = GradDot(IX, IY, Seed, FX, FY);
		const float B = GradDot(IX + 1, IY, Seed, FX - 1.0f, FY);
		const float C = GradDot(IX, IY + 1, Seed, FX, FY - 1.0f);
		const float D = GradDot(IX + 1, IY + 1, Seed, FX - 1.0f, FY - 1.0f);
		return (A + (B - A) * U + ((C + (D - C) * U) - (A + (B - A) * U)) * V) * 1.5f;
	}

	float NoisePeriodic(float X, float Y, int32_t Period, uint32_t Seed)
	{
		const float FX0 = std::floor(X), FY0 = std::floor(Y);
		const int32_t IX = static_cast<int32_t>(FX0), IY = static_cast<int32_t>(FY0);
		const float FX = X - FX0, FY = Y - FY0;
		const float U = Fade(FX), V = Fade(FY);
		const int32_t X0 = ((IX % Period) + Period) % Period, X1 = (X0 + 1) % Period;
		const int32_t Y0 = ((IY % Period) + Period) % Period, Y1 = (Y0 + 1) % Period;
		const float A = GradDot(X0, Y0, Seed, FX, FY);
		const float B = GradDot(X1, Y0, Seed, FX - 1.0f, FY);
		const float C = GradDot(X0, Y1, Seed, FX, FY - 1.0f);
		const float D = GradDot(X1, Y1, Seed, FX - 1.0f, FY - 1.0f);
		const float Top = A + (B - A) * U;
		const float Bottom = C + (D - C) * U;
		return (Top + (Bottom - Top) * V) * 1.5f;
	}

	float Fbm2D(float X, float Y, int32_t Octaves, uint32_t Seed)
	{
		float Sum = 0.0f, Amp = 0.5f, Norm = 0.0f;
		for (int32_t O = 0; O < Octaves; ++O)
		{
			Sum += Amp * Noise2D(X, Y, Seed + static_cast<uint32_t>(O) * 101u);
			Norm += Amp;
			X = X * 2.03f + 1.7f;
			Y = Y * 2.03f - 2.3f;
			Amp *= 0.5f;
		}
		return Sum / Norm;
	}

	FParams DefaultParams(EBiome Biome, int32_t Seed)
	{
		FParams P;
		P.Seed = Seed;
		P.Biome = Biome;
		FRng Rng(HashU(static_cast<uint32_t>(Seed) * 31u + static_cast<uint32_t>(Biome) * 7919u + 5u));
		switch (Biome)
		{
		case EBiome::Alpine:   P.SizeMeters = 12000.0f;  P.Relief = Rng.R(2000.0f, 2800.0f); break;
		case EBiome::Arctic:   P.SizeMeters = 12000.0f;  P.Relief = Rng.R(1600.0f, 2300.0f); break;
		case EBiome::Forest:   P.SizeMeters = 9000.0f;  P.Relief = Rng.R(900.0f, 1400.0f); break;
		case EBiome::Hills:    P.SizeMeters = 7000.0f;  P.Relief = Rng.R(420.0f, 680.0f); break;
		case EBiome::Desert:   P.SizeMeters = 5000.0f;  P.Relief = Rng.R(480.0f, 720.0f); break;
		case EBiome::Volcanic: P.SizeMeters = 10000.0f; P.Relief = Rng.R(1900.0f, 2600.0f); break;
		default: break;
		}
		P.Ruggedness = Rng.R(0.8f, 1.25f);
		return P;
	}

	bool Generate(const FParams& InParams, FResult& Out)
	{
		FParams P = InParams;
		int32_t N = 256;
		while (N < P.Resolution && N < 2048) { N *= 2; }
		P.Resolution = N;
		if (P.SizeMeters < 100.0f || P.Relief <= 1.0f)
		{
			return false;
		}

		const FShape Shape = MakeShape(P);
		const FBiomeCfg Cfg = MakeBiomeCfg(P);
		const bool bVolcano = P.Biome == EBiome::Volcanic;
		const bool bDesert = P.Biome == EBiome::Desert;
		// The fluvial stage of the desert works on a nominal mountain; the cliff profile is applied afterwards.
		const float WorkRelief = bDesert ? P.SizeMeters * 0.16f : P.Relief;

		FFlow Flow;
		std::vector<float> H, U, K, SlopeLim, Tmp;
		std::vector<uint8_t> Fixed;

		const int32_t LevelN[3] = { N / 4, N / 2, N };
		const int32_t LevelIt[3] = { Cfg.ItCoarse, Cfg.ItMid, Cfg.ItFine };
		float KScale = 1.0f;
		const float UNominal = 1.0f;

		for (int32_t Level = 0; Level < 3; ++Level)
		{
			const int32_t LN = LevelN[Level];
			const float Cell = P.SizeMeters / static_cast<float>(LN);
			const size_t Count = static_cast<size_t>(LN) * static_cast<size_t>(LN);

			if (Level > 0)
			{
				Upsample(H, LevelN[Level - 1], Tmp, 0.55f, Shape.Seed ^ (0x900u + static_cast<uint32_t>(Level)));
				H.swap(Tmp);
			}
			else
			{
				H.assign(Count, 0.0f);
			}
			U.resize(Count);
			K.resize(Count);
			SlopeLim.resize(Count);
			Fixed.resize(Count);
			for (int32_t Y = 0; Y < LN; ++Y)
			{
				for (int32_t X = 0; X < LN; ++X)
				{
					const size_t I = static_cast<size_t>(Y * LN + X);
					const float PX = (static_cast<float>(X) + 0.5f) / static_cast<float>(LN) * 2.0f - 1.0f;
					const float PY = (static_cast<float>(Y) + 0.5f) / static_cast<float>(LN) * 2.0f - 1.0f;
					const bool bBorder = X == 0 || Y == 0 || X == LN - 1 || Y == LN - 1;
					if (bVolcano)
					{
						const float C = Shape.Cone(PX, PY);
						Fixed[I] = (bBorder || C <= 0.0005f) ? 1 : 0;
						U[I] = 0.0f;
						if (Level == 0)
						{
							H[I] = C * WorkRelief * (1.0f + 0.02f * Noise2D(PX * 20.0f, PY * 20.0f, Shape.Seed ^ 0x3u));
						}
					}
					else
					{
						const float Up = Shape.Uplift(PX, PY);
						Fixed[I] = (bBorder || Up <= 0.0005f) ? 1 : 0;
						U[I] = Up * UNominal;
						if (Level == 0)
						{
							H[I] = Up * WorkRelief * 0.02f * (1.0f + 0.5f * Noise2D(PX * 30.0f, PY * 30.0f, Shape.Seed ^ 0x3u));
						}
					}
					K[I] = Shape.Hardness(PX, PY);
					SlopeLim[I] = Shape.SlopeLimit(PX, PY);
					if (Fixed[I]) { H[I] = 0.0f; }
				}
			}

			FFluvial F;
			F.M = Cfg.M;
			F.MaxSlope = Cfg.MaxSlope;
			F.Diffusion = Cfg.Diffusion;
			F.Iterations = LevelIt[Level];
			F.LowSlopeFactor = Cfg.LowSlope;
			F.RefHeight = WorkRelief * 0.7f;
			if (bVolcano)
			{
				// Decay: no uplift, erosion bites into the cone.
				const float KBase = 22.0f / WorkRelief;
				F.Dt = WorkRelief * 0.0022f * (0.4f + 0.6f * P.Erosion);
				for (float& KV : K) { KV *= KBase; }
			}
			else
			{
				// Steady state relief is roughly 22 * U / K for m = 0.45 on catchments of a few kilometres.
				const float KBase = 22.0f * UNominal / WorkRelief * KScale;
				const float TotalTime = 1.6f * WorkRelief / UNominal;
				F.Dt = TotalTime / static_cast<float>(Cfg.ItCoarse);
				for (float& KV : K) { KV *= KBase; }
			}

			if (Level == 2 && Cfg.DetailAmp > 0.0f)
			{
				// Rock detail before the last fluvial pass so that channels cut through it.
				for (int32_t Y = 1; Y < LN - 1; ++Y)
				{
					for (int32_t X = 1; X < LN - 1; ++X)
					{
						const size_t I = static_cast<size_t>(Y * LN + X);
						if (Fixed[I]) { continue; }
						const float PX = static_cast<float>(X) / static_cast<float>(LN), PY = static_cast<float>(Y) / static_cast<float>(LN);
						const float SX = (H[I + 1] - H[I - 1]) / (2.0f * Cell), SY = (H[I + static_cast<size_t>(LN)] - H[I - static_cast<size_t>(LN)]) / (2.0f * Cell);
						const float Slope = std::sqrt(SX * SX + SY * SY);
						const float R = Ridged(PX * 34.0f, PY * 34.0f, 4, Shape.Seed ^ 0x61u) - 0.4f;
						H[I] += R * Cfg.DetailAmp * WorkRelief * Clamp01(Slope * 1.5f) * Clamp01(H[I] / (0.08f * WorkRelief));
					}
				}
			}

			StreamPower(LN, Cell, H, U, K, SlopeLim, Fixed, F, Flow);

			if (Level == 0 && !bVolcano)
			{
				float MaxH = 0.0f;
				for (float V : H) { MaxH = std::max(MaxH, V); }
				if (MaxH > 1.0f)
				{
					const float Ratio = MaxH / WorkRelief;
					for (float& V : H) { V /= Ratio; }
					KScale = Ratio;
				}
			}
		}

		const float Cell = P.SizeMeters / static_cast<float>(N);
		const size_t Count = static_cast<size_t>(N) * static_cast<size_t>(N);
		std::vector<float> Deposit(Count, 0.0f), Trace(Count, 0.0f);
		std::vector<float> Erod;

		if (bDesert)
		{
			// Turn the dissected upland into mesas: talus apron, cap rock cliff, flat top. Outlines follow the eroded contours.
			FRng Rng(Shape.Seed ^ 0x777u);
			float MaxH = 0.0f;
			for (float V : H) { MaxH = std::max(MaxH, V); }
			// Rank every cell by height so that a chosen share of the footprint becomes mesa top, whatever the eroded shape was.
			std::vector<float> Cdf(4097, 0.0f);
			{
				std::vector<uint32_t> Hist(4096, 0u);
				uint32_t Total = 0;
				for (size_t I = 0; I < Count; ++I)
				{
					if (!Fixed[I]) { Hist[static_cast<size_t>(std::min(4095.0f, Clamp01(H[I] / MaxH) * 4095.0f))]++; ++Total; }
				}
				uint32_t Run = 0;
				for (size_t B = 0; B < 4096; ++B) { Run += Hist[B]; Cdf[B + 1] = static_cast<float>(Run) / static_cast<float>(std::max(1u, Total)); }
			}
			const float CliffAt = 1.0f - Rng.R(0.16f, 0.32f);
			const float BenchAt = Rng.R(0.5f, 0.7f);
			const bool bBench = Rng.F() < 0.6f;
			const float ApronTop = Rng.R(0.34f, 0.48f);
			const float ApronPow = Rng.R(2.0f, 3.0f);
			Erod.assign(Count, 1.0f);
			std::vector<float> TalusMap(Count, Cfg.Talus);
			for (int32_t Y = 0; Y < N; ++Y)
			{
				for (int32_t X = 0; X < N; ++X)
				{
					const size_t I = static_cast<size_t>(Y * N + X);
					if (Fixed[I]) { continue; }
					const float PX = static_cast<float>(X) / static_cast<float>(N), PY = static_cast<float>(Y) / static_cast<float>(N);
					const float Q = Clamp01(H[I] / MaxH) * 4095.0f;
					const size_t QB = static_cast<size_t>(Q);
					float D = Lerp(Cdf[QB], Cdf[std::min<size_t>(QB + 1, 4096)], Q - static_cast<float>(QB));
					D = Clamp01(D + 0.02f * Noise2D(PX * 6.0f, PY * 6.0f, Shape.Seed ^ 0x99u) * Clamp01(D * 4.0f));
					float V;
					float Hard = 0.0f;
					if (D < CliffAt)
					{
						const float T = D / CliffAt;
						V = ApronTop * std::pow(T, ApronPow);
						if (bBench)
						{
							// A lower, thinner ledge part of the way up the apron.
							const float Step = SmoothStep(BenchAt - 0.012f, BenchAt + 0.012f, T);
							V = ApronTop * (std::pow(T, ApronPow) * 0.78f + 0.22f * Step);
							Hard = Step * (1.0f - SmoothStep(BenchAt + 0.012f, BenchAt + 0.06f, T));
						}
					}
					else
					{
						const float Rise = SmoothStep(CliffAt, CliffAt + 0.012f, D);
						const float Top = (D - CliffAt) / (1.0f - CliffAt);
						V = Lerp(ApronTop, 0.93f + 0.07f * std::pow(Top, 0.8f), Rise);
						Hard = 1.0f;
					}
					H[I] = V * P.Relief;
					Erod[I] = Lerp(1.0f, 0.05f, Hard);
					TalusMap[I] = Lerp(Cfg.Talus, 3.2f, Hard);
				}
			}
			Thermal(N, Cell, H, Fixed, &TalusMap, Cfg.Talus, Cfg.ThermalIt, Deposit);
		}

		// Buttresses and cliff bands: relief on steep faces that the droplets then cut through.
		if (Cfg.Breakup > 0.0f)
		{
			std::vector<float> Add(Count, 0.0f);
			for (int32_t Y = 1; Y < N - 1; ++Y)
			{
				for (int32_t X = 1; X < N - 1; ++X)
				{
					const size_t I = static_cast<size_t>(Y * N + X);
					if (Fixed[I]) { continue; }
					const float SX = (H[I + 1] - H[I - 1]) / (2.0f * Cell), SY = (H[I + static_cast<size_t>(N)] - H[I - static_cast<size_t>(N)]) / (2.0f * Cell);
					const float Steep = SmoothStep(0.45f, 1.0f, std::sqrt(SX * SX + SY * SY));
					if (Steep <= 0.0f) { continue; }
					const float PX = static_cast<float>(X) / static_cast<float>(N), PY = static_cast<float>(Y) / static_cast<float>(N);
					const float Big = Ridged(PX * 48.0f + 9.0f, PY * 48.0f - 4.0f, 3, Shape.Seed ^ 0x71u) - 0.42f;
					const float Small = Ridged(PX * 130.0f - 3.0f, PY * 130.0f + 8.0f, 2, Shape.Seed ^ 0x72u) - 0.42f;
					Add[I] = (Big * 0.011f + Small * 0.004f) * P.Relief * Cfg.Breakup * Steep;
				}
			}
			for (size_t I = 0; I < Count; ++I) { H[I] += Add[I]; }
		}

		// Fine gullies.
		{
			for (float& V : H) { V /= Cell; }
			FDroplets D;
			const float Res = static_cast<float>(N) / 1024.0f;
			D.Count = static_cast<int32_t>(800000.0f * Res * Res * Cfg.DropletScale * std::max(0.0f, P.Erosion));
			D.MaxLife = static_cast<int32_t>(56.0f * Res);
			D.Radius = N >= 1024 ? 2 : 1;
			if (D.Count > 0)
			{
				RunDroplets(N, H, Fixed, Erod.empty() ? nullptr : &Erod, D, Shape.Seed ^ 0xD0u, Deposit, Trace);
			}
			for (float& V : H) { V *= Cell; }
		}

		if (!bDesert)
		{
			Thermal(N, Cell, H, Fixed, nullptr, Cfg.Talus, Cfg.ThermalIt, Deposit);
		}

		// Ice cap: a smooth dome that buries the valleys and leaves the peaks standing out as nunataks.
		std::vector<float> Ice;
		if (P.Biome == EBiome::Arctic)
		{
			Ice.assign(Count, 0.0f);
			FRng Rng(Shape.Seed ^ 0x1CEu);
			const float IceTop = P.Relief * Rng.R(0.26f, 0.40f);
			for (int32_t Y = 0; Y < N; ++Y)
			{
				for (int32_t X = 0; X < N; ++X)
				{
					const size_t I = static_cast<size_t>(Y * N + X);
					if (Fixed[I]) { continue; }
					const float PX = (static_cast<float>(X) + 0.5f) / static_cast<float>(N) * 2.0f - 1.0f;
					const float PY = (static_cast<float>(Y) + 0.5f) / static_cast<float>(N) * 2.0f - 1.0f;
					const float B = Shape.Base(PX, PY);
					const float Dome = std::sqrt(std::min(B, 1.1f) / 1.1f) * (0.85f + 0.15f * Noise2D(PX * 1.5f, PY * 1.5f, Shape.Seed ^ 0x1CFu));
					const float Surface = IceTop * Dome + 6.0f * Noise2D(PX * 25.0f, PY * 25.0f, Shape.Seed ^ 0x1D0u);
					const float Diff = Surface - H[I];
					const float Blend = 25.0f;
					// Smooth maximum.
					const float T = Clamp01(0.5f + 0.5f * Diff / Blend);
					const float NewH = Lerp(H[I], Surface, T) + Blend * T * (1.0f - T);
					Ice[I] = T;
					H[I] = NewH;
				}
			}
		}

		// Normalise to the requested relief, then build the skirt.
		{
			float MaxH = 0.0f;
			for (size_t I = 0; I < Count; ++I) { if (!Fixed[I]) { MaxH = std::max(MaxH, H[I]); } }
			const float Scale = MaxH > 1.0f ? P.Relief / MaxH : 1.0f;
			for (float& V : H) { V *= Scale; }
		}

		Out.N = N;
		Out.CellSize = Cell;
		Out.Outside.assign(Count, 0);

		// Masks from the final surface.
		Route(N, H, Fixed, Flow);
		Out.Flow.resize(Count);
		{
			const float Res = static_cast<float>(N) / 1024.0f;
			const float LogLo = 2.5f + 2.0f * std::log2(Res);
			float TraceNorm = 0.0f;
			for (float V : Trace) { TraceNorm = std::max(TraceNorm, V); }
			for (size_t I = 0; I < Count; ++I)
			{
				const float A = std::log2(Flow.Area[I]);
				float V = Clamp01((A - LogLo) / 8.0f);
				V = std::max(V, Clamp01(Trace[I] / 40.0f) * 0.6f);
				Out.Flow[I] = Fixed[I] ? 0.0f : V;
			}
			Blur(N, Out.Flow, 1);
		}
		Out.Deposit.resize(Count);
		for (size_t I = 0; I < Count; ++I)
		{
			float V = Clamp01(Deposit[I] * 0.3f);
			if (!Ice.empty()) { V = std::max(V * (1.0f - Ice[I]), Ice[I]); }
			Out.Deposit[I] = Fixed[I] ? 0.0f : V;
		}
		Blur(N, Out.Deposit, 1);

		for (int32_t Y = 0; Y < N; ++Y)
		{
			for (int32_t X = 0; X < N; ++X)
			{
				const size_t I = static_cast<size_t>(Y * N + X);
				const float PX = (static_cast<float>(X) + 0.5f) / static_cast<float>(N) * 2.0f - 1.0f;
				const float PY = (static_cast<float>(Y) + 0.5f) / static_cast<float>(N) * 2.0f - 1.0f;
				const float B = bVolcano ? Shape.Cone(PX, PY) : Shape.Base(PX, PY);
				const float Lim = bVolcano ? 0.012f : 0.04f;
				const float O = 1.0f - Clamp01(B / Lim);
				H[I] -= P.SkirtDrop * O * O;
				Out.Outside[I] = Fixed[I];
			}
		}

		ComputeOcclusion(N, Cell, H, Out.Occlusion);

		float MinH = 1.0e30f, MaxH = -1.0e30f;
		for (float V : H) { MinH = std::min(MinH, V); MaxH = std::max(MaxH, V); }
		Out.MinHeight = MinH;
		Out.MaxHeight = MaxH;
		Out.Height.swap(H);
		return true;
	}
}
