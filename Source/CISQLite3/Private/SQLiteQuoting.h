// Copyright (c) 2016 conflict.industries MIT License (MIT)

#pragma once

#include "CoreMinimal.h"

// Helpers for splicing caller-supplied text into SQL that cannot use bound parameters
// (DDL statements, and query fragments assembled by the Blueprint nodes for later execution).
namespace SQLiteQuoting
{
	/** Quotes an identifier (table, column, index name) as "...", doubling any inner ". */
	inline FString QuoteIdentifier(const FString& Identifier)
	{
		return TEXT("\"") + Identifier.Replace(TEXT("\""), TEXT("\"\""), ESearchCase::CaseSensitive) + TEXT("\"");
	}

	/** Quotes a value as an SQL string literal '...', doubling any inner '. */
	inline FString QuoteStringLiteral(const FString& Value)
	{
		return TEXT("'") + Value.Replace(TEXT("'"), TEXT("''"), ESearchCase::CaseSensitive) + TEXT("'");
	}
}
