#pragma once
#include "CoreMinimal.h"

namespace RoomComicImport
{
    inline bool ParseOrder(const FString& Name, TArray<int32>& Parts)
    {
        Parts.Reset();
        TArray<FString> Tokens;
        Name.ParseIntoArray(Tokens, TEXT("-"), false);
        for (const FString& Token : Tokens)
        {
            if (Token.IsEmpty() || Token.Len() > 8) return false;
            for (TCHAR C : Token) if (C < '0' || C > '9') return false;
            Parts.Add(FCString::Atoi(*Token));
        }
        return !Parts.IsEmpty();
    }

    inline bool Less(const FString& A, const FString& B)
    {
        TArray<int32> Left, Right;
        ParseOrder(A, Left);
        ParseOrder(B, Right);
        for (int32 I = 0; I < FMath::Min(Left.Num(), Right.Num()); ++I)
            if (Left[I] != Right[I]) return Left[I] < Right[I];
        if (Left.Num() != Right.Num()) return Left.Num() < Right.Num();
        return A < B;
    }
}
