// See OTGGlbModel.h.

#include "Glb/OTGGlbModel.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogOTGGlbModel, Log, All);

namespace
{
	using FObj = TSharedPtr<FJsonObject>;
	using FList = TArray<TSharedPtr<FJsonValue>>;

	// (a field that isn't there, or isn't what it should be, is just not there)
	const FList& ListOf(const FObj& O, const TCHAR* Key)
	{
		static const FList None;
		const FList* L = nullptr;
		return O.IsValid() && O->TryGetArrayField(Key, L) ? *L : None;
	}
	FObj ObjOf(const FObj& O, const TCHAR* Key)
	{
		const FObj* V = nullptr;
		return O.IsValid() && O->TryGetObjectField(Key, V) ? *V : FObj();
	}
	FObj At(const FList& L, int32 I)
	{
		const FObj* V = nullptr;
		return L.IsValidIndex(I) && L[I].IsValid() && L[I]->TryGetObject(V) ? *V : FObj();
	}
	double Num(const FObj& O, const TCHAR* Key, double Else)
	{
		double V = 0;
		return O.IsValid() && O->TryGetNumberField(Key, V) && FMath::IsFinite(V) ? V : Else;
	}
	// (a count, an offset, an index: -1 for none, or for one that can't be)
	int64 Whole(const FObj& O, const TCHAR* Key, int64 Else)
	{
		const double V = Num(O, Key, double(Else));
		return V >= 0 && V < 4e9 ? int64(V) : -1;
	}
	bool Numbers(const FObj& O, const TCHAR* Key, double* Out, int32 N)
	{
		const FList& L = ListOf(O, Key);
		if (L.Num() < N) return false;
		double V[16];
		for (int32 i = 0; i < N; i++) if (!L[i].IsValid() || !L[i]->TryGetNumber(V[i]) || !FMath::IsFinite(V[i])) return false;
		for (int32 i = 0; i < N; i++) Out[i] = V[i];
		return true;
	}

	struct FView
	{
		const uint8* Data = nullptr;
		int64 Count = 0, Stride = 0;
		int32 Comps = 0, Type = 0;
		bool bNorm = false;
		explicit operator bool() const { return Data && Count > 0; }
		float Get(int64 i, int32 c) const
		{
			const uint8* P = Data + i * Stride;
			// (copied out: nothing says a file's numbers are aligned)
			switch (Type)
			{
			case 5126: { float v; FMemory::Memcpy(&v, P + c * 4, 4); return FMath::IsFinite(v) ? v : 0.f; }
			case 5125: { uint32 v; FMemory::Memcpy(&v, P + c * 4, 4); return float(v); }
			case 5123: { uint16 v; FMemory::Memcpy(&v, P + c * 2, 2); return bNorm ? v / 65535.f : v; }
			case 5122: { int16 v; FMemory::Memcpy(&v, P + c * 2, 2); return bNorm ? FMath::Max(v / 32767.f, -1.f) : v; }
			case 5121: return bNorm ? P[c] / 255.f : P[c];
			case 5120: return bNorm ? FMath::Max(int8(P[c]) / 127.f, -1.f) : int8(P[c]);
			}
			return 0;
		}
		uint32 Index(int64 i) const
		{
			const uint8* P = Data + i * Stride;
			if (Type == 5125) { uint32 v; FMemory::Memcpy(&v, P, 4); return v; }
			if (Type == 5123) { uint16 v; FMemory::Memcpy(&v, P, 2); return v; }
			return P[0];
		}
	};

	struct FReader
	{
		otg::FGlbModel& M;
		FString& Problem;
		bool bShape;
		otg::FGlbLimits Limits;
		FObj J;
		TArray<uint8> Bin;
		int32 Visits = 0;
		int64 Vertices = 0;

		bool Fail(const TCHAR* Why) { if (Problem.IsEmpty()) Problem = Why; return false; }

		bool Range(int32 View, const uint8*& Data, int64& Len, int64& Stride)
		{
			const FObj V = At(ListOf(J, TEXT("bufferViews")), View);
			if (!V.IsValid() || Whole(V, TEXT("buffer"), 0) != 0) return false;
			const int64 Off = Whole(V, TEXT("byteOffset"), 0), N = Whole(V, TEXT("byteLength"), -1);
			Stride = Whole(V, TEXT("byteStride"), 0);
			if (Off < 0 || N <= 0 || Stride < 0 || Stride > 4096 || Off + N > Bin.Num()) return false;
			Data = Bin.GetData() + Off;
			Len = N;
			return true;
		}

		FView Accessor(int64 I, int32 Comps)
		{
			FView A;
			const FObj O = I >= 0 && I < MAX_int32 ? At(ListOf(J, TEXT("accessors")), int32(I)) : FObj();
			if (!O.IsValid()) return A;
			FString Kind;
			O->TryGetStringField(TEXT("type"), Kind);
			const int32 Has = Kind == TEXT("SCALAR") ? 1 : Kind == TEXT("VEC2") ? 2 : Kind == TEXT("VEC3") ? 3 : Kind == TEXT("VEC4") ? 4 : 0;
			const int64 Type = Whole(O, TEXT("componentType"), -1), Count = Whole(O, TEXT("count"), -1), Off = Whole(O, TEXT("byteOffset"), 0);
			const int32 Size = Type == 5126 || Type == 5125 ? 4 : Type == 5123 || Type == 5122 ? 2 : Type == 5121 || Type == 5120 ? 1 : 0;
			const uint8* Data = nullptr;
			int64 Len = 0, Stride = 0;
			const int64 View = Whole(O, TEXT("bufferView"), -1);
			if (Has < Comps || !Size || Count <= 0 || Off < 0 || View < 0 || View >= MAX_int32 || !Range(int32(View), Data, Len, Stride)) return A;
			if (!Stride) Stride = int64(Has) * Size;
			if (Off + Stride * (Count - 1) + int64(Has) * Size > Len) return A;
			A.Data = Data + Off; A.Count = Count; A.Stride = Stride; A.Comps = Has; A.Type = int32(Type);
			O->TryGetBoolField(TEXT("normalized"), A.bNorm);
			return A;
		}

		bool Node(int32 I, const FMatrix44d& Up, int32 Depth)
		{
			// (a file can point its nodes at each other in a ring)
			if (Depth > 64 || ++Visits > 100000) return Fail(TEXT("its parts are nested too deep"));
			const FObj N = At(ListOf(J, TEXT("nodes")), I);
			if (!N.IsValid()) return true;
			FMatrix44d L = FMatrix44d::Identity;
			double V[16];
			if (Numbers(N, TEXT("matrix"), V, 16))
			{
				// (glTF's matrices are by column for column vectors: Unreal's are by row for row vectors, the same sixteen numbers)
				for (int32 r = 0; r < 4; r++) for (int32 c = 0; c < 4; c++) L.M[r][c] = V[r * 4 + c];
			}
			else
			{
				FVector T = FVector::ZeroVector, S = FVector::OneVector;
				FQuat4d Q = FQuat4d::Identity;
				if (Numbers(N, TEXT("translation"), V, 3)) T = FVector(V[0], V[1], V[2]);
				if (Numbers(N, TEXT("scale"), V, 3)) S = FVector(V[0], V[1], V[2]);
				if (Numbers(N, TEXT("rotation"), V, 4)) Q = FQuat4d(V[0], V[1], V[2], V[3]).GetNormalized();
				for (int32 a = 0; a < 3; a++)
				{
					const FVector X = Q.RotateVector(FVector(a == 0, a == 1, a == 2)) * S[a];
					L.M[a][0] = X.X; L.M[a][1] = X.Y; L.M[a][2] = X.Z;
					L.M[3][a] = T[a];
				}
			}
			const FMatrix44d W = L * Up;
			if (const int64 Mesh = Whole(N, TEXT("mesh"), -1); Mesh >= 0 && Mesh < MAX_int32)
				for (const TSharedPtr<FJsonValue>& P : ListOf(At(ListOf(J, TEXT("meshes")), int32(Mesh)), TEXT("primitives")))
				{
					const FObj* O = nullptr;
					if (P.IsValid() && P->TryGetObject(O) && !Primitive(*O, W)) return false;
				}
			for (const TSharedPtr<FJsonValue>& C : ListOf(N, TEXT("children")))
			{
				double K = -1;
				if (C.IsValid() && C->TryGetNumber(K) && K >= 0 && K < 1e9 && !Node(int32(K), W, Depth + 1)) return false;
			}
			return true;
		}

		bool Primitive(const FObj& P, const FMatrix44d& W)
		{
			if (Whole(P, TEXT("mode"), 4) != 4) return true;   // (lines, points and strips: nothing to draw)
			const FObj Attr = ObjOf(P, TEXT("attributes"));
			const FView Pos = Accessor(Whole(Attr, TEXT("POSITION"), -1), 3);
			if (!Pos) return true;
			const int64 IdxI = Whole(P, TEXT("indices"), -1);
			const FView Idx = Accessor(IdxI, 1);
			if (IdxI >= 0 && (!Idx || Idx.Type == 5126 || Idx.Type == 5120 || Idx.Type == 5122)) return true;
			const int64 N = (Idx ? Idx.Count : Pos.Count) / 3;
			Vertices += Pos.Count;
			if (int64(M.Triangles) + N > Limits.Triangles || Vertices > int64(Limits.Triangles) * 3)
			{
				if (Problem.IsEmpty()) Problem = FString::Printf(TEXT("it has more than %s triangles: simplify it (in Blender, the Decimate modifier)"), *FText::AsNumber(Limits.Triangles).ToString());
				return false;
			}
			const double Det = W.RotDeterminant();
			const int64 Mat = Whole(P, TEXT("material"), -1);
			const int32 MatI = Mat >= 0 && Mat < M.Materials.Num() ? int32(Mat) : -1;
			otg::FGlbPart* To = M.Parts.FindByPredicate([MatI](const otg::FGlbPart& X) { return X.Material == MatI; });
			if (!To) { To = &M.Parts.AddDefaulted_GetRef(); To->Material = MatI; }
			TArray<int32> Tri;
			Tri.Reserve(int32(N * 3));
			for (int64 t = 0; t < N; t++)
			{
				int32 K[3];
				bool bOk = true;
				for (int32 c = 0; c < 3; c++)
				{
					const uint32 V = Idx ? Idx.Index(t * 3 + c) : uint32(t * 3 + c);
					bOk &= V < uint64(Pos.Count);
					K[c] = int32(V);
				}
				if (!bOk || K[0] == K[1] || K[1] == K[2] || K[0] == K[2]) continue;
				if (Det < 0) Swap(K[1], K[2]);   // (a mirrored part's triangles face the other way)
				Tri.Append(K, 3);
			}
			TArray<FVector3f> Where;
			Where.SetNumUninitialized(int32(Pos.Count));
			for (int32 i = 0; i < Where.Num(); i++)
			{
				const FVector4 Q = W.TransformPosition(FVector(Pos.Get(i, 0), Pos.Get(i, 1), Pos.Get(i, 2)));
				Where[i] = FVector3f(float(Q.X), float(Q.Y), float(Q.Z));
				if (!FMath::IsFinite(Where[i].X + Where[i].Y + Where[i].Z)) return Fail(TEXT("its points can't be read"));
			}
			for (int32 i : Tri) M.Box += Where[i];
			M.Triangles += Tri.Num() / 3;
			const int32 First = To->Positions.Num();
			if (bShape)
			{
				To->Positions.Append(Where);
				for (int32 i : Tri) To->Indices.Add(First + i);
				return true;
			}

			// its texture coordinates (moved and scaled as its colour picture's are: the usual KHR_texture_transform)
			const FObj MatO = At(ListOf(J, TEXT("materials")), MatI);
			const FObj Pic = ObjOf(ObjOf(MatO, TEXT("pbrMetallicRoughness")), TEXT("baseColorTexture"));
			const FObj Move = ObjOf(ObjOf(Pic, TEXT("extensions")), TEXT("KHR_texture_transform"));
			double Off[2] = { 0, 0 }, Sc[2] = { 1, 1 };
			Numbers(Move, TEXT("offset"), Off, 2);
			Numbers(Move, TEXT("scale"), Sc, 2);
			const double Rot = Num(Move, TEXT("rotation"), 0), Co = FMath::Cos(Rot), Si = FMath::Sin(Rot);
			const int64 Set = Whole(Move, TEXT("texCoord"), Whole(Pic, TEXT("texCoord"), 0));
			const FView Uv = Accessor(Whole(Attr, Set == 1 ? TEXT("TEXCOORD_1") : TEXT("TEXCOORD_0"), -1), 2);
			const FView Nrm = Accessor(Whole(Attr, TEXT("NORMAL"), -1), 3);
			const int64 ColI = Whole(Attr, TEXT("COLOR_0"), -1);
			const FView Col = Accessor(ColI, 3);
			const bool bNrm = Nrm && Nrm.Count >= Pos.Count, bUv = Uv && Uv.Count >= Pos.Count, bCol = Col && Col.Count >= Pos.Count;
			// (normals go by the inverse transpose, so a stretched part's still stand square to it)
			const FMatrix44d Ni = FMath::Abs(Det) > 1e-12 ? W.Inverse().GetTransposed() : W;
			auto Vertex = [&](int32 i, const FVector3f& Flat)
			{
				To->Positions.Add(Where[i]);
				FVector3f Q = bNrm ? FVector3f(FVector(Ni.TransformVector(FVector(Nrm.Get(i, 0), Nrm.Get(i, 1), Nrm.Get(i, 2))))).GetSafeNormal() : Flat;
				To->Normals.Add(Q.IsNearlyZero() || Q.ContainsNaN() ? FVector3f(0, 1, 0) : Q);
				const double U0 = bUv ? Uv.Get(i, 0) * Sc[0] : 0, V0 = bUv ? Uv.Get(i, 1) * Sc[1] : 0;
				To->UVs.Add(FVector2f(float(U0 * Co + V0 * Si + Off[0]), float(-U0 * Si + V0 * Co + Off[1])));
				To->Colors.Add(bCol ? FLinearColor(Col.Get(i, 0), Col.Get(i, 1), Col.Get(i, 2), Col.Comps > 3 ? Col.Get(i, 3) : 1.f) : FLinearColor::White);
			};
			if (bNrm)
			{
				for (int32 i = 0; i < Where.Num(); i++) Vertex(i, FVector3f::ZeroVector);
				for (int32 i : Tri) To->Indices.Add(First + i);
			}
			else   // (none in the file: each face flat, as glTF says)
				for (int32 t = 0; t + 2 < Tri.Num(); t += 3)
				{
					const FVector3f F = FVector3f::CrossProduct(Where[Tri[t + 1]] - Where[Tri[t]], Where[Tri[t + 2]] - Where[Tri[t]]).GetSafeNormal();
					for (int32 c = 0; c < 3; c++) { To->Indices.Add(To->Positions.Num()); Vertex(Tri[t + c], F); }
				}
			return true;
		}

		// (from the triangles and their texture coordinates: a file's own are often left out)
		static void Tangents(otg::FGlbPart& P)
		{
			TArray<FVector3f> T, B;
			T.SetNumZeroed(P.Positions.Num());
			B.SetNumZeroed(P.Positions.Num());
			for (int32 t = 0; t + 2 < P.Indices.Num(); t += 3)
			{
				const int32 I0 = P.Indices[t], I1 = P.Indices[t + 1], I2 = P.Indices[t + 2];
				const FVector3f E1 = P.Positions[I1] - P.Positions[I0], E2 = P.Positions[I2] - P.Positions[I0];
				const FVector2f D1 = P.UVs[I1] - P.UVs[I0], D2 = P.UVs[I2] - P.UVs[I0];
				const float Dt = D1.X * D2.Y - D2.X * D1.Y;
				if (!FMath::IsFinite(Dt) || FMath::Abs(Dt) < 1e-14f) continue;
				const FVector3f Tu = (E1 * D2.Y - E2 * D1.Y) / Dt, Bv = (E2 * D1.X - E1 * D2.X) / Dt;
				if (Tu.ContainsNaN() || Bv.ContainsNaN()) continue;
				const float A = FVector3f::CrossProduct(E1, E2).Size();
				for (int32 i : { I0, I1, I2 }) { T[i] += Tu.GetSafeNormal() * A; B[i] += Bv.GetSafeNormal() * A; }
			}
			P.Tangents.SetNumUninitialized(P.Positions.Num());
			for (int32 i = 0; i < T.Num(); i++)
			{
				const FVector3f N = P.Normals[i];
				FVector3f X = (T[i] - N * FVector3f::DotProduct(N, T[i])).GetSafeNormal();
				if (X.IsNearlyZero()) X = (FVector3f(1, 0, 0) - N * N.X).GetSafeNormal();
				if (X.IsNearlyZero()) X = (FVector3f(0, 0, 1) - N * N.Z).GetSafeNormal();
				P.Tangents[i] = FVector4f(X.X, X.Y, X.Z, FVector3f::DotProduct(FVector3f::CrossProduct(N, X), B[i]) < 0 ? -1.f : 1.f);
			}
		}

		int32 PictureOf(const FObj& Slot)
		{
			const int64 T = Whole(Slot, TEXT("index"), -1);
			const int64 S = T >= 0 && T < MAX_int32 ? Whole(At(ListOf(J, TEXT("textures")), int32(T)), TEXT("source"), -1) : -1;
			return S >= 0 && S < M.Pictures.Num() && M.Pictures[int32(S)].Num() ? int32(S) : -1;
		}

		void Materials()
		{
			for (int32 i = 0; i < FMath::Min(ListOf(J, TEXT("images")).Num(), 256); i++)
			{
				TArray<uint8>& Px = M.Pictures.AddDefaulted_GetRef();
				const int64 V = Whole(At(ListOf(J, TEXT("images")), i), TEXT("bufferView"), -1);
				const uint8* Data = nullptr;
				int64 Len = 0, Stride = 0;
				if (!bShape && V >= 0 && V < MAX_int32 && Range(int32(V), Data, Len, Stride)) Px.Append(Data, int32(Len));
			}
			for (int32 i = 0; i < FMath::Min(ListOf(J, TEXT("materials")).Num(), 256); i++)
			{
				otg::FGlbMaterial& X = M.Materials.AddDefaulted_GetRef();
				const FObj O = At(ListOf(J, TEXT("materials")), i), P = ObjOf(O, TEXT("pbrMetallicRoughness"));
				auto Share = [](double V) { return float(FMath::Clamp(V, 0.0, 1.0)); };
				double C[4] = { 1, 1, 1, 1 }, G[3] = { 0, 0, 0 };
				Numbers(P, TEXT("baseColorFactor"), C, 4);
				X.BasePic = PictureOf(ObjOf(P, TEXT("baseColorTexture")));
				X.MetalRoughPic = PictureOf(ObjOf(P, TEXT("metallicRoughnessTexture")));
				X.Metal = Share(Num(P, TEXT("metallicFactor"), 1));
				X.Rough = Share(Num(P, TEXT("roughnessFactor"), 1));
				// (the older way older downloads have: a colour and a gloss)
				if (const FObj Old = ObjOf(ObjOf(O, TEXT("extensions")), TEXT("KHR_materials_pbrSpecularGlossiness")); Old.IsValid())
				{
					Numbers(Old, TEXT("diffuseFactor"), C, 4);
					X.BasePic = PictureOf(ObjOf(Old, TEXT("diffuseTexture")));
					X.MetalRoughPic = -1;
					X.Metal = 0;
					X.Rough = 1 - Share(Num(Old, TEXT("glossinessFactor"), 0.3));
				}
				X.Base = FLinearColor(Share(C[0]), Share(C[1]), Share(C[2]), Share(C[3]));
				const FObj Bump = ObjOf(O, TEXT("normalTexture"));
				X.BumpPic = PictureOf(Bump);
				X.Bump = float(FMath::Clamp(Num(Bump, TEXT("scale"), 1), 0.0, 4.0));
				Numbers(O, TEXT("emissiveFactor"), G, 3);
				const double Power = FMath::Clamp(Num(ObjOf(ObjOf(O, TEXT("extensions")), TEXT("KHR_materials_emissive_strength")), TEXT("emissiveStrength"), 1), 0.0, 20.0);
				X.Glow = FLinearColor(float(Share(G[0]) * Power), float(Share(G[1]) * Power), float(Share(G[2]) * Power), 1);
				X.GlowPic = PictureOf(ObjOf(O, TEXT("emissiveTexture")));
				FString Mode;
				if (O.IsValid()) O->TryGetStringField(TEXT("alphaMode"), Mode);
				X.Mode = Mode == TEXT("MASK") ? otg::FGlbMaterial::EMode::Cut : Mode == TEXT("BLEND") ? otg::FGlbMaterial::EMode::Glass : otg::FGlbMaterial::EMode::Solid;
				X.Cut = Share(Num(O, TEXT("alphaCutoff"), 0.5));
			}
		}
	};

	uint32 Word(const TArray<uint8>& B, int64 At) { uint32 V; FMemory::Memcpy(&V, B.GetData() + At, 4); return V; }
}

void otg::FGlbModel::Turn(float Degrees)
{
	if (FMath::IsNearlyZero(Degrees)) return;
	float S, C;
	FMath::SinCos(&S, &C, FMath::DegreesToRadians(Degrees));
	// (from above, with x to the right and z down the page, clockwise)
	auto Go = [S, C](float& X, float& Z) { const float A = X * C - Z * S, B = X * S + Z * C; X = A; Z = B; };
	Box = FBox3f(ForceInit);
	for (FGlbPart& P : Parts)
	{
		for (FVector3f& V : P.Positions) Go(V.X, V.Z);
		for (FVector3f& V : P.Normals) Go(V.X, V.Z);
		for (FVector4f& V : P.Tangents) Go(V.X, V.Z);
		for (int32 i : P.Indices) Box += P.Positions[i];
	}
}

bool otg::ReadGlbModel(const FString& File, FGlbModel& Out, FString& Problem, bool bShape, const FGlbLimits& Limits)
{
	Out = FGlbModel();
	Problem.Empty();
	auto Fail = [&](const TCHAR* Why) { if (Problem.IsEmpty()) Problem = Why; Out = FGlbModel(); UE_LOG(LogOTGGlbModel, Warning, TEXT("%s: %s"), *File, *Problem); return false; };
	const int64 Size = IFileManager::Get().FileSize(*File);
	if (Size > FMath::Min(Limits.FileBytes, int64(MAX_int32))) return Fail(*FString::Printf(TEXT("the file is %lld MB: %lld MB at most"), Size >> 20, Limits.FileBytes >> 20));
	TArray<uint8> B;
	if (Size < 28 || !FFileHelper::LoadFileToArray(B, *File) || B.Num() < 28) return Fail(TEXT("the file can't be read"));
	if (FMemory::Memcmp(B.GetData(), "glTF", 4) != 0 || Word(B, 4) != 2) return Fail(TEXT("it isn't a .glb model (glTF 2.0)"));
	const int64 JsonLen = Word(B, 12);
	if (Word(B, 16) != 0x4E4F534Au || 20 + JsonLen > B.Num()) return Fail(TEXT("the file is damaged"));
	FReader R{ Out, Problem, bShape, Limits };
	{
		const FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(B.GetData() + 20), int32(JsonLen));
		const FString Text(Conv.Length(), Conv.Get());
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), R.J) || !R.J.IsValid()) return Fail(TEXT("the file is damaged"));
	}
	for (int64 P = 20 + Align(JsonLen, 4); P + 8 <= B.Num();)
	{
		const int64 Len = Word(B, P);
		if (Word(B, P + 4) == 0x004E4942u)
		{
			if (P + 8 + Len > B.Num()) return Fail(TEXT("the file is cut short"));
			R.Bin.Append(B.GetData() + P + 8, int32(Len));
			break;
		}
		P += 8 + Align(Len, 4);
	}
	B.Empty();
	for (const TSharedPtr<FJsonValue>& V : ListOf(R.J, TEXT("extensionsRequired")))
	{
		FString E;
		if (!V.IsValid() || !V->TryGetString(E)) continue;
		if (E.Contains(TEXT("draco")) || E.Contains(TEXT("meshopt"))) return Fail(TEXT("it's compressed: export it again with compression off"));
		if (E.Contains(TEXT("texture_webp")) || E.Contains(TEXT("texture_basisu")) || E.Contains(TEXT("texture_avif"))) return Fail(TEXT("its pictures are in a format the game can't read: export it with PNG or JPEG ones"));
	}
	if (!R.Bin.Num()) return Fail(TEXT("its points aren't in the file: export it as one .glb"));
	R.Materials();

	// the scene it opens on; a file with none: every node that isn't in another
	TArray<int32> Roots;
	auto Add = [](const FList& L, TArray<int32>& To) { for (const TSharedPtr<FJsonValue>& V : L) { double K = -1; if (V.IsValid() && V->TryGetNumber(K) && K >= 0 && K < 1e9) To.Add(int32(K)); } };
	const int64 Scene = Whole(R.J, TEXT("scene"), 0);
	if (Scene >= 0 && Scene < MAX_int32) Add(ListOf(At(ListOf(R.J, TEXT("scenes")), int32(Scene)), TEXT("nodes")), Roots);
	if (!Roots.Num())
	{
		TArray<int32> In;
		const FList& Nodes = ListOf(R.J, TEXT("nodes"));
		for (int32 i = 0; i < Nodes.Num(); i++) Add(ListOf(At(Nodes, i), TEXT("children")), In);
		const TSet<int32> Inner(In);
		for (int32 i = 0; i < Nodes.Num(); i++) if (!Inner.Contains(i)) Roots.Add(i);
	}
	for (int32 I : Roots) if (!R.Node(I, FMatrix44d::Identity, 0)) return Fail(TEXT("it can't be read"));
	Out.Parts.RemoveAll([](const FGlbPart& P) { return !P.Indices.Num(); });
	if (!Out.Parts.Num() || !Out.Box.IsValid) return Fail(TEXT("there's nothing in it to draw"));
	if (!bShape) for (FGlbPart& P : Out.Parts) FReader::Tangents(P);
	return true;
}
