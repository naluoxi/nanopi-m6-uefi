/** @file Bounded little-endian M6P v1 TLV codec.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/
#include "Profile.h"

#define NAME_TAG  40
#define BUILD_TAG 41
#define IPV4_TAG  42
#define URL_TAG   43
#define HEADER    8

STATIC
BOOLEAN
Valid (
  PROFILE *P
  )
{
  STATIC CONST UINT32 Max[] = { 0, 60, 2, 3, 9999, 9999, 9999, 2, 1, 1, 1,
                                1, 2, 1, 1, 1, 2, 30, 32, 32, 32 };
  UINT32 *V = P->Value;
  STATIC_ASSERT (ARRAY_SIZE (Max) == FieldEnd, "profile field bounds");
  for (UINTN I = 1; I < FieldEnd; I++) {
    if (V[I] > Max[I]) {
      return FALSE;
    }
    if (I >= DiskRank && V[I]) {
      for (UINTN J = DiskRank; J < I; J++) {
        if (V[J] == V[I]) {
          return FALSE;
        }
      }
    }
  }

  return V[Fdt] && V[Tables] && V[WaitSeconds] && P->Name[0] && P->Build[0] &&
         (!P->Private || (P->Net.StaticIpv4 <= 1 && M6ValidUrl (P->Net.Url)));
}

STATIC
UINTN
PutText (
  UINT8 *B,
  UINT8 Tag,
  CONST CHAR16 *Text
  )
{
  UINTN N = StrLen (Text);
  B[0] = Tag;
  B[1] = (UINT8)N;
  for (UINTN I = 0; I < N; I++) {
    B[2 + I] = (UINT8)Text[I];
  }
  return N + 2;
}

EFI_STATUS
ProfileEncode (
  PROFILE *P,
  UINT8 *B,
  UINTN *Size
  )
{
  UINTN N = HEADER;
  UINT32 Crc;
  STATIC_ASSERT (HEADER + FieldEnd * 6 + 26 + 66 + 19 + M6_URL_CAPACITY + 2 + 4 < PROFILE_LIMIT, "profile too large");
  if (!Valid (P)) {
    return EFI_INVALID_PARAMETER;
  }
  CopyMem (B, "M6PF", 4);
  B[4] = 1;
  B[5] = 1; // M6 V1 board ID
  for (UINTN I = 1; I < FieldEnd; I++) {
    B[N++] = (UINT8)I;
    B[N++] = 4;
    WriteUnaligned32 ((UINT32 *)(B + N), P->Value[I]);
    N += 4;
  }
  N += PutText (B + N, NAME_TAG, P->Name);
  N += PutText (B + N, BUILD_TAG, P->Build);
  if (P->Private) {
    B[N++] = IPV4_TAG;
    B[N++] = 17;
    B[N++] = P->Net.StaticIpv4;
    CopyMem (B + N, P->Net.Address, 4);
    CopyMem (B + N + 4, P->Net.Mask, 4);
    CopyMem (B + N + 8, P->Net.Gateway, 4);
    CopyMem (B + N + 12, P->Net.Dns, 4);
    N += 16;
    N += PutText (B + N, URL_TAG, P->Net.Url);
  }
  WriteUnaligned16 ((UINT16 *)(B + 6), (UINT16)(N - HEADER));
  Crc = CalculateCrc32 (B, N);
  WriteUnaligned32 ((UINT32 *)(B + N), Crc);
  *Size = N + 4;
  return EFI_SUCCESS;
}

EFI_STATUS
ProfileDecode (
  UINT8 *B,
  UINTN Size,
  PROFILE *P
  )
{
  BOOLEAN Seen[URL_TAG + 1] = { FALSE };
  UINTN Pos = HEADER;
  UINTN End;
  ZeroMem (P, sizeof (*P));
  if (Size < HEADER + 4 || Size > PROFILE_LIMIT || CompareMem (B, "M6PF", 4) ||
      ReadUnaligned16 ((UINT16 *)(B + 6)) != Size - HEADER - 4) {
    return EFI_COMPROMISED_DATA;
  }
  End = Size - 4;
  if (CalculateCrc32 (B, End) != ReadUnaligned32 ((UINT32 *)(B + End))) {
    return EFI_CRC_ERROR;
  }
  if (B[4] != 1 || B[5] != 1) {
    return EFI_INCOMPATIBLE_VERSION;
  }
  M6NetworkDefaults (&P->Net);
  while (Pos < End) {
    if (End - Pos < 2) {
      return EFI_COMPROMISED_DATA;
    }
    UINTN Tag = B[Pos++];
    UINTN N = B[Pos++];
    UINT8 *Data = B + Pos;
    if (N > End - Pos || Tag > URL_TAG || Seen[Tag]) {
      return EFI_COMPROMISED_DATA;
    }
    Seen[Tag] = TRUE;
    Pos += N;
    if (Tag > 0 && Tag < FieldEnd && N == 4) {
      P->Value[Tag] = ReadUnaligned32 ((UINT32 *)Data);
    } else if (Tag == IPV4_TAG && N == 17) {
      P->Net.StaticIpv4 = Data[0];
      CopyMem (P->Net.Address, Data + 1, 4);
      CopyMem (P->Net.Mask, Data + 5, 4);
      CopyMem (P->Net.Gateway, Data + 9, 4);
      CopyMem (P->Net.Dns, Data + 13, 4);
    } else if (Tag == NAME_TAG || Tag == BUILD_TAG || Tag == URL_TAG) {
      CHAR16 *Text = Tag == NAME_TAG ? P->Name : Tag == BUILD_TAG ? P->Build : P->Net.Url;
      if (N >= (Tag == NAME_TAG ? ARRAY_SIZE (P->Name) :
                Tag == BUILD_TAG ? ARRAY_SIZE (P->Build) : ARRAY_SIZE (P->Net.Url))) {
        return EFI_COMPROMISED_DATA;
      }
      for (UINTN I = 0; I < N; I++) {
        if (Data[I] < 32 || Data[I] > 126) {
          return EFI_COMPROMISED_DATA;
        }
        Text[I] = Data[I];
      }
    } else {
      return EFI_COMPROMISED_DATA;
    }
  }
  for (UINTN I = 1; I < FieldEnd; I++) {
    if (!Seen[I]) {
      return EFI_COMPROMISED_DATA;
    }
  }
  P->Private = Seen[IPV4_TAG];
  return Seen[URL_TAG] == P->Private && Valid (P) ? EFI_SUCCESS : EFI_COMPROMISED_DATA;
}
