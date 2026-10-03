#include "SQLiteBlueprintFunctionLibrary.h"
#include "CoreMinimal.h"
#include "Misc/CString.h"
#include "SQLiteQuoting.h"




int32 USQLiteBlueprintFunctionLibrary::CastToInt(FString SQLiteResultValue)
{
	return FCString::Atoi(*SQLiteResultValue);
}


bool USQLiteBlueprintFunctionLibrary::CastToBoolean(FString SQLiteResultValue)
{
	return FCString::Atoi(*SQLiteResultValue) > 0;
}

//--------------------------------------------------------------------------------------------------------------

float USQLiteBlueprintFunctionLibrary::CastToFloat(FString SQLiteResultValue)
{
	return FCString::Atof(*SQLiteResultValue);
}

//--------------------------------------------------------------------------------------------------------------

FSQLiteQueryTermExpectedNode USQLiteBlueprintFunctionLibrary::QueryStart(FSQLiteQueryTermExpectedNode LogicOperationOrNone)
{
	return FSQLiteQueryTermExpectedNode(LogicOperationOrNone.Query, TEXT("("));
}

//--------------------------------------------------------------------------------------------------------------

FSQLiteQueryLogicExpectedNode USQLiteBlueprintFunctionLibrary::QueryEnd(const FSQLiteQueryLogicExpectedNode& LastQueryTerm)
{
	return FSQLiteQueryLogicExpectedNode(LastQueryTerm.Query, TEXT(")"));
}

//--------------------------------------------------------------------------------------------------------------

FSQLiteQueryLogicExpectedNode USQLiteBlueprintFunctionLibrary::QueryTerm(const FSQLiteQueryTermExpectedNode& LogicOperation, FString Field, FString Operator, FString Value)
{
	return FSQLiteQueryLogicExpectedNode(LogicOperation.Query, FString::Printf(TEXT("%s %s %s"), *Field, *Operator, *SQLiteQuoting::QuoteStringLiteral(Value)));
}

//--------------------------------------------------------------------------------------------------------------

FSQLiteQueryTermExpectedNode USQLiteBlueprintFunctionLibrary::QueryLogicAnd(const FSQLiteQueryLogicExpectedNode& LHS)
{
	return FSQLiteQueryTermExpectedNode(LHS.Query, TEXT(" AND "));
}

//--------------------------------------------------------------------------------------------------------------

FSQLiteQueryTermExpectedNode USQLiteBlueprintFunctionLibrary::QueryLogicOr(const FSQLiteQueryLogicExpectedNode& LHS)
{
	return FSQLiteQueryTermExpectedNode(LHS.Query, TEXT(" OR "));
}
//--------------------------------------------------------------------------------------------------------------

FSQLiteQueryFinalizedQuery USQLiteBlueprintFunctionLibrary::QueryFinal(const FSQLiteQueryLogicExpectedNode& QueryEndNode)
{
	return FSQLiteQueryFinalizedQuery(QueryEndNode.Query);
}

namespace
{
	/** Column definition shared by the type nodes: "<name>" <TYPE> [PRIMARY KEY [AUTOINCREMENT]] [UNIQUE]. */
	FSQLiteTableField MakeTableField(const FString& FieldName, const TCHAR* Type, const bool PK, const bool AI, const bool Unique)
	{
		FSQLiteTableField f;
		f.FieldType = Type;
		f.FieldName = FieldName;

		FString outStr = SQLiteQuoting::QuoteIdentifier(FieldName) + TEXT(" ") + Type;
		if (PK)
		{
			outStr += TEXT(" PRIMARY KEY");
			if (AI)
			{
				outStr += TEXT(" AUTOINCREMENT");
			}
		}

		if (Unique)
		{
			outStr += TEXT(" UNIQUE");
		}

		f.ResultStr = outStr;
		return f;
	}
}

FSQLiteTableField USQLiteBlueprintFunctionLibrary::SQLiteINTEGER(const FString FieldName, const bool PK, const bool AI,
	const bool Unique)
{
	// SQLite only accepts AUTOINCREMENT on an INTEGER PRIMARY KEY, so AI implies PK. This also keeps
	// the behaviour of existing graphs that set AI without PK (they always got an autoincrement key).
	return MakeTableField(FieldName, TEXT("INTEGER"), PK || AI, AI, Unique);
}

FSQLiteTableField USQLiteBlueprintFunctionLibrary::SQLiteTEXT(const FString FieldName, const bool PK,
	const bool Unique)
{
	return MakeTableField(FieldName, TEXT("TEXT"), PK, false, Unique);
}

FSQLiteTableField USQLiteBlueprintFunctionLibrary::SQLiteREAL(const FString FieldName, const bool PK,
	const bool Unique)
{
	return MakeTableField(FieldName, TEXT("REAL"), PK, false, Unique);
}

FSQLiteTableField USQLiteBlueprintFunctionLibrary::SQLiteNUMERIC(const FString FieldName, const bool PK,
	const bool Unique)
{
	return MakeTableField(FieldName, TEXT("NUMERIC"), PK, false, Unique);
}

FSQLitePrimaryKey USQLiteBlueprintFunctionLibrary::SQLitePrimaryKey(const TArray<FSQLiteTableField> Fields)
{
	FSQLitePrimaryKey result;

	TArray<FString> columns;
	for (const FSQLiteTableField& field : Fields)
	{
		if (field.FieldName.Len() > 0)
		{
			columns.Add(SQLiteQuoting::QuoteIdentifier(field.FieldName));
		}
	}

	if (columns.Num() > 0)
	{
		result.ResultStr = TEXT("PRIMARY KEY (") + FString::Join(columns, TEXT(", ")) + TEXT(")");
	}

	return result;
}

FSQLiteIndex USQLiteBlueprintFunctionLibrary::SQLiteIndexFunction(const TArray<FSQLiteTableField> Fields, FString idxName, bool Unique)
{
	FSQLiteIndex i;
	i.IndexName = idxName;

	TArray<FString> columns;
	for (const FSQLiteTableField& fld : Fields)
	{
		columns.Add(SQLiteQuoting::QuoteIdentifier(fld.FieldName));
	}

	// $$$TABLE_NAME$$$ is replaced by the quoted table name in CreateIndex / CreateIndexes.
	i.ResultStr = FString::Printf(TEXT("CREATE %sINDEX %s ON $$$TABLE_NAME$$$ (%s);"),
		Unique ? TEXT("UNIQUE ") : TEXT(""), *SQLiteQuoting::QuoteIdentifier(idxName), *FString::Join(columns, TEXT(", ")));

	return i;
}
