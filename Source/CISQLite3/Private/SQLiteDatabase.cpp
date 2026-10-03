#include "SQLiteDatabase.h"
#include "CoreMinimal.h"
#include "CISQLite3.h"
#include "Misc/Paths.h"
#include "HAL/PlatformFile.h"
#include "HAL/PlatformFileManager.h"
#include "UObject/Class.h"
#include "UObject/UnrealType.h"
#include "SQLiteQuoting.h"

#define LOGSQLITE(verbosity, text) UE_LOG(LogCISQLite3, verbosity, TEXT("SQLite: %s"), text)

TMap<FString, FString> USQLiteDatabase::Databases;

//--------------------------------------------------------------------------------------------------------------

USQLiteDatabase::USQLiteDatabase(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::RegisterDatabase(FString Name, FString Filename, bool RelativeToGameContentDirectory)
{
	FString actualFilename = Filename;

	if (RelativeToGameContentDirectory)
	{
		actualFilename = FPaths::ProjectContentDir() + Filename;
	}
		
	if (!IsValidDatabase(actualFilename, true))
	{
		FString message = "Unable to add database '" + actualFilename + "', it is not valid (problems opening it)!";
		LOGSQLITE(Error, *message);
		return false;
	}

	if (IsDatabaseRegistered(Name))
	{
		FString message = "Database '" + actualFilename + "' is already registered, skipping.";
		LOGSQLITE(Warning, *message);
		return true;
	}

	Databases.Add(Name, actualFilename);

	FString successMessage = "Registered SQLite database '" + actualFilename + "' successfully.";
	LOGSQLITE(Verbose, *successMessage);
	return true;

}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::GetDataIntoObject(const FString& DatabaseName, const FString& Query, UObject* ObjectToPopulate)
{
	//////////////////////////////////////////////////////////////////////////
	// Check input validness.
	//////////////////////////////////////////////////////////////////////////

	if (ObjectToPopulate == nullptr)
	{
		LOGSQLITE(Error, TEXT("ObjectToPopulate needs to be set to get any results!"));
		return false;
	}

	//////////////////////////////////////////////////////////////////////////
	// Validate the database
	//////////////////////////////////////////////////////////////////////////

	if (!IsDatabaseRegistered(DatabaseName) ||
		!IsValidDatabase(Databases[DatabaseName], false))
	{
		LOGSQLITE(Error, *FString::Printf(TEXT("Unable to get data into object, invalid database '%s'"), *DatabaseName));
		return false;
	}

	if (!CanOpenDatabase(Databases[DatabaseName]))
	{
		LOGSQLITE(Error, *FString::Printf(TEXT("Unable to open database '%s'"), *DatabaseName));
		return false;
	}

	//////////////////////////////////////////////////////////////////////////
	// Get the results
	//////////////////////////////////////////////////////////////////////////

	SQLiteQueryResult queryResult = RunQueryAndGetResults(DatabaseName, Query);

	if (queryResult.Success && queryResult.Results.Num() > 0)
	{
		AssignResultsToObjectProperties(queryResult.Results[0], ObjectToPopulate);
		return true;
	}
	else if (!queryResult.Success)
	{
		LOGSQLITE(Error, *FString::Printf(TEXT("Query resulted in an error: '%s'"), *queryResult.ErrorMessage));
		return false;
	}
	else if (queryResult.Results.Num() == 0)
	{
		LOGSQLITE(Error, TEXT("Query returned zero rows, no data to assign to object properties."));
		return false;
	}

	return false;
}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::GetDataIntoObjectBP(const FSQLiteDatabaseReference& DataSource, TArray<FString> Fields,
	FSQLiteQueryFinalizedQuery Query, UObject* ObjectToPopulate)
{
	//////////////////////////////////////////////////////////////////////////
	// Check input validness.
	//////////////////////////////////////////////////////////////////////////

	if (ObjectToPopulate == nullptr)
	{
		LOGSQLITE(Error, TEXT("ObjectToPopulate needs to be set to get any results!"));
		return false;
	}

	if (DataSource.Tables.Num() == 0)
	{
		LOGSQLITE(Error, TEXT("The query needs the table name!"));
		return false;
	}

	if (Fields.Num() == 0)
	{
		LOGSQLITE(Error, TEXT("The query needs fields! You may use * to get all fields."));
		return false;
	}

	//////////////////////////////////////////////////////////////////////////
	// Validate the database
	//////////////////////////////////////////////////////////////////////////

	if (!IsDatabaseRegistered(DataSource.DatabaseName) ||
		!IsValidDatabase(Databases[DataSource.DatabaseName], true))
	{
		LOGSQLITE(Error, TEXT("Unable to get data to object, database validation failed!"));
		return false;
	}


	//////////////////////////////////////////////////////////////////////////
	// Get the results
	//////////////////////////////////////////////////////////////////////////

	FString constructedQuery = ConstructQuery(DataSource.Tables, Fields, Query, 1, 0);

	SQLiteQueryResult queryResult = RunQueryAndGetResults(DataSource.DatabaseName, constructedQuery);

	if (queryResult.Success && queryResult.Results.Num() > 0)
	{
		AssignResultsToObjectProperties(queryResult.Results[0], ObjectToPopulate);
		return true;
	}
	else if (!queryResult.Success)
	{
		LOGSQLITE(Error, *FString::Printf(TEXT("Query resulted in an error: '%s'"), *queryResult.ErrorMessage));
		return false;
	}
	else if (queryResult.Results.Num() == 0)
	{
		LOGSQLITE(Error, TEXT("Query returned zero rows, no data to assign to object properties."));
		return false;
	}

	return false;

}

//--------------------------------------------------------------------------------------------------------------

TMap<FString, FProperty*> USQLiteDatabase::CollectProperties(UObject* SourceObject)
{

	UClass* SourceObjectClass = SourceObject->GetClass();
	TMap<FString, FProperty*> Props;
	for (TFieldIterator<FProperty> PropIt(SourceObjectClass, EFieldIteratorFlags::SuperClassFlags::IncludeSuper);
		PropIt; ++PropIt)
	{
		Props.Add(*PropIt->GetNameCPP(), *PropIt);
	}

	return Props;
}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::IsDatabaseRegistered(FString DatabaseName)
{
	return Databases.Contains(DatabaseName);
}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::CanOpenDatabase(FString DatabaseFilename)
{
	sqlite3* db = nullptr;
	// sqlite3_open expects a UTF-8 path, same as the other open sites.
	const bool opened = sqlite3_open(TCHAR_TO_UTF8(*DatabaseFilename), &db) == SQLITE_OK;

	// Close even after a failed open: sqlite3_open hands back a handle that must be released.
	sqlite3_close(db);
	return opened;
}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::IsValidDatabase(FString DatabaseFilename, bool TestByOpening)
{
	if (FPlatformFileManager::Get().GetPlatformFile().FileExists(*DatabaseFilename))
	{
		if (TestByOpening)
		{
			return CanOpenDatabase(DatabaseFilename);
		}
		else
		{
			return true;
		}
	}

	return false;
}

//--------------------------------------------------------------------------------------------------------------

FSQLiteQueryResult USQLiteDatabase::GetData(const FString& DatabaseName, const FString& Query)
{
	FSQLiteQueryResult result;

	//////////////////////////////////////////////////////////////////////////
	// Validate the database
	//////////////////////////////////////////////////////////////////////////

	if (!IsDatabaseRegistered(DatabaseName) ||
		!IsValidDatabase(Databases[DatabaseName], true))
	{
		LOGSQLITE(Error, TEXT("Unable to get data to object, database validation failed!"));
		result.Success = false;
		result.ErrorMessage = TEXT("Database validation failed");
		return result;
	}

	//////////////////////////////////////////////////////////////////////////
	// Get the results
	//////////////////////////////////////////////////////////////////////////

	SQLiteQueryResult queryResult = RunQueryAndGetResults(DatabaseName, Query);
	result.Success = queryResult.Success;
	result.ErrorMessage = queryResult.ErrorMessage;

	for (const SQLiteResultValue& row : queryResult.Results)
	{
		FSQLiteQueryResultRow outRow;
		for (const SQLiteResultField& field : row.Fields)
		{
			FSQLiteKeyValuePair outField;
			outField.Key = field.Name;
			outField.Value = field.ToString();
			outField.IsNull = field.Type == SQLiteResultValueTypes::Null;

			outRow.Fields.Add(outField);
		}
		result.ResultRows.Add(outRow);
	}

	return result;

}

//--------------------------------------------------------------------------------------------------------------

FSQLiteQueryResult USQLiteDatabase::GetDataBP(const FSQLiteDatabaseReference& DataSource,
	TArray<FString> Fields, FSQLiteQueryFinalizedQuery Query, int32 MaxResults, int32 ResultOffset)
{

	FSQLiteQueryResult result;

	//////////////////////////////////////////////////////////////////////////
	// Check input validness.
	//////////////////////////////////////////////////////////////////////////

	if (DataSource.Tables.Num() == 0)
	{
		LOGSQLITE(Error, TEXT("The query needs at least one table name!"));
		result.Success = false;
		result.ErrorMessage = TEXT("No table given");
		return result;
	}

	if (Fields.Num() == 0)
	{
		LOGSQLITE(Error, TEXT("The query needs fields! You can use * to get all fields."));
		result.Success = false;
		result.ErrorMessage = TEXT("No fields given");
		return result;
	}

	FString constructedQuery = ConstructQuery(DataSource.Tables, Fields, Query, MaxResults, ResultOffset);

	return GetData(DataSource.DatabaseName, constructedQuery);

}

//--------------------------------------------------------------------------------------------------------------

FString USQLiteDatabase::ConstructQuery(TArray<FString> Tables, TArray<FString> Fields,
	FSQLiteQueryFinalizedQuery QueryObject, int32 MaxResults, int32 ResultOffset)
{
	FString fieldString;
	for (int32 i = 0; i < Fields.Num(); i++)
	{
		fieldString.Append(Fields[i] + (i < Fields.Num() - 1 ? "," : ""));
	}

	FString tableList = FString::Join(Tables, TEXT(","));
	TArray<FString> allQueryParams;

	allQueryParams.Add(FString::Printf(TEXT("SELECT %s FROM %s"), *fieldString, *tableList));

	if (QueryObject.Query.Len() > 0)
	{
		allQueryParams.Add(FString::Printf(TEXT("WHERE %s"), *QueryObject.Query));
	}

	if (MaxResults >= 0)
	{
		allQueryParams.Add(FString::Printf(TEXT("LIMIT %i"), MaxResults));
	}

	if (ResultOffset > 0)
	{
		allQueryParams.Add(FString::Printf(TEXT("OFFSET %i"), ResultOffset));
	}

	FString finalQuery = FString::Join(allQueryParams, TEXT(" "));
	return finalQuery;

}

//--------------------------------------------------------------------------------------------------------------

void USQLiteDatabase::PrepareStatement(const FString* DatabaseName, const FString* Query, sqlite3** Db, int32** SqlReturnCode,
	sqlite3_stmt** PreparedStatement) {

	*Db = nullptr;
	*PreparedStatement = nullptr;

	const FString* Filename = Databases.Find(**DatabaseName);
	if (Filename == nullptr)
	{
		LOGSQLITE(Error, *FString::Printf(TEXT("PrepareStatement - database '%s' is not registered."), **DatabaseName));
		**SqlReturnCode = SQLITE_CANTOPEN;
		return;
	}

	int32 i = sqlite3_open(TCHAR_TO_UTF8(**Filename), Db);

	if (i != SQLITE_OK)
	{
		// *Db is still valid for sqlite3_errmsg and must be closed by the caller.
		**SqlReturnCode = i;
		return;
	}

	**SqlReturnCode = sqlite3_prepare_v2(*Db, TCHAR_TO_UTF8(**Query), -1, PreparedStatement, nullptr);
}

//--------------------------------------------------------------------------------------------------------------

FSQLiteTable USQLiteDatabase::CreateTable(const FString DatabaseName, const FString TableName,
	const TArray<FSQLiteTableField> Fields, const FSQLitePrimaryKey PK)
{
	FSQLiteTable t;
	t.DatabaseName = DatabaseName;
	t.TableName = TableName;
	t.Fields = Fields;
	t.PK = PK;

	// Field definitions come from the column type nodes, which quote the column name.
	TArray<FString> definitions;
	bool columnPrimaryKeyExists = false;

	for (const FSQLiteTableField& field : Fields)
	{
		if (field.ResultStr.Len() > 2)
		{
			if (field.ResultStr.Contains(TEXT("PRIMARY KEY")))
			{
				columnPrimaryKeyExists = true;
			}
			definitions.Add(field.ResultStr);
		}
	}

	// SQLite allows one primary key per table: a column-level PRIMARY KEY wins over the
	// table-level PK argument, which would otherwise declare it a second time.
	if (PK.ResultStr.Len() > 2)
	{
		if (columnPrimaryKeyExists)
		{
			LOGSQLITE(Warning, *FString::Printf(TEXT("CreateTable - '%s': a field already declares PRIMARY KEY, ignoring the PK argument."), *TableName));
		}
		else
		{
			definitions.Add(PK.ResultStr);
		}
	}

	const FString query = FString::Printf(TEXT("CREATE TABLE IF NOT EXISTS %s (%s);"),
		*SQLiteQuoting::QuoteIdentifier(TableName), *FString::Join(definitions, TEXT(", ")));

	t.Created = ExecSql(DatabaseName, query);

	return t;

}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::DropTable(const FString DatabaseName, const FString TableName)
{
	bool idxCrSts = true;


	FString query = "DROP TABLE " + SQLiteQuoting::QuoteIdentifier(TableName);

	//LOGSQLITE(Warning, *query);

	idxCrSts = ExecSql(DatabaseName, query);

	return idxCrSts;

}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::TruncateTable(const FString DatabaseName, const FString TableName)
{
	bool idxCrSts = true;


	FString query = "DELETE FROM " + SQLiteQuoting::QuoteIdentifier(TableName) + ";";

	//LOGSQLITE(Warning, *query);

	idxCrSts = ExecSql(DatabaseName, query);

	return idxCrSts;

}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::Vacuum(const FString DatabaseName)
{
	bool idxCrSts = true;


	FString query = "VACUUM; ";

	//LOGSQLITE(Warning, *query);

	idxCrSts = ExecSql(DatabaseName, query);

	return idxCrSts;

}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::ExecSql(const FString DatabaseName, const FString Query) {
	//LOGSQLITE(Warning, *query);

	const FString* Filename = Databases.Find(DatabaseName);
	if (Filename == nullptr)
	{
		LOGSQLITE(Error, *FString::Printf(TEXT("ExecSql - database '%s' is not registered."), *DatabaseName));
		return false;
	}

	bool execStatus = false;

	char* zErrMsg = nullptr;
	sqlite3* db = nullptr;

	int32 i = sqlite3_open(TCHAR_TO_UTF8(**Filename), &db);

	if (i == SQLITE_OK)
	{
		int32 k = sqlite3_exec(db, TCHAR_TO_UTF8(*Query), nullptr, nullptr, &zErrMsg);

		if (k == SQLITE_OK)
		{
			execStatus = true;
		}
		else
		{
			LOGSQLITE(Warning, *FString::Printf(TEXT("ExecSql - Query Exec Failed: %s"),
				zErrMsg != nullptr ? *FString(UTF8_TO_TCHAR(zErrMsg)) : TEXT("unknown error")));
			sqlite3_free(zErrMsg);
		}
	}
	else
	{
		LOGSQLITE(Warning, *FString::Printf(TEXT("ExecSql - DB Open failed: %s"),
			db != nullptr ? *FString(UTF8_TO_TCHAR(sqlite3_errmsg(db))) : TEXT("unknown error")));
	}

	// Close even after a failed open: sqlite3_open hands back a handle that must be released.
	sqlite3_close(db);

	return execStatus;
}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::CreateIndexes(const FString DatabaseName, const FString TableName, const TArray<FSQLiteIndex> Indexes)
{
	bool idxCrSts = true;

	for (const FSQLiteIndex& idx : Indexes)
	{
		if (idx.ResultStr.Len() > 2) {
			FString query = idx.ResultStr.Replace(TEXT("$$$TABLE_NAME$$$"), *SQLiteQuoting::QuoteIdentifier(TableName));

			//LOGSQLITE(Warning, *query);

			idxCrSts = ExecSql(DatabaseName, query);
			if (!idxCrSts) {
				//LOGSQLITE(Warning, TEXT("ExecSql break"));
				break;
			}
		}

	}

	return idxCrSts;

}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::CreateIndex(const FString DatabaseName, const FString TableName, const FSQLiteIndex Index)
{
	bool idxCrSts = true;

	FString query = Index.ResultStr.Replace(TEXT("$$$TABLE_NAME$$$"), *SQLiteQuoting::QuoteIdentifier(TableName));

	//LOGSQLITE(Warning, *query);

	idxCrSts = ExecSql(DatabaseName, query);

	return idxCrSts;

}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::DropIndex(const FString DatabaseName, const FString IndexName)
{
	bool idxCrSts = true;

	FString query = "DROP INDEX " + SQLiteQuoting::QuoteIdentifier(IndexName);

	//LOGSQLITE(Warning, *query);

	idxCrSts = ExecSql(DatabaseName, query);

	return idxCrSts;

}

//--------------------------------------------------------------------------------------------------------------

bool USQLiteDatabase::IsTableExists(const FString DatabaseName, const FString TableName)
{

	sqlite3* db = nullptr;
	int32 sqlReturnCode = 0;
	int32* sqlReturnCode1 = &sqlReturnCode;
	sqlite3_stmt* preparedStatement = nullptr;

	FString Query = "SELECT * FROM sqlite_master WHERE type='table' AND name=?1;";

	PrepareStatement(&DatabaseName, &Query, &db, &sqlReturnCode1, &preparedStatement);
	sqlReturnCode = *sqlReturnCode1;

	if (sqlReturnCode == SQLITE_OK)
	{
		// Bind the name as UTF-8 text instead of splicing it into the SQL.
		FTCHARToUTF8 tableNameUtf8(*TableName);
		sqlReturnCode = sqlite3_bind_text(preparedStatement, 1, tableNameUtf8.Get(), tableNameUtf8.Length(), SQLITE_TRANSIENT);
	}

	if (sqlReturnCode != SQLITE_OK)
	{
		FString error = "SQL error: " + FString(db != nullptr ? UTF8_TO_TCHAR(sqlite3_errmsg(db)) : TEXT("database not available"));
		LOGSQLITE(Error, *error);
		LOGSQLITE(Error, *FString::Printf(TEXT("The attempted query was: %s"), *Query));
		sqlite3_finalize(preparedStatement);
		sqlite3_close(db);
		return false;
	}

	// A single row is enough to know the table exists.
	bool tableExists = sqlite3_step(preparedStatement) == SQLITE_ROW;

	//////////////////////////////////////////////////////////////////////////
	// Release the statement and close the connection
	//////////////////////////////////////////////////////////////////////////

	sqlite3_finalize(preparedStatement);
	sqlite3_close(db);

	return tableExists;

}

void USQLiteDatabase::InsertRowsIntoTable(const FString DatabaseName, const FString TableName, TArray<FSQLiteTableRowSimulator> rowsOfFields){
	const FString* Filename = Databases.Find(DatabaseName);
	if (Filename == nullptr)
	{
		LOGSQLITE(Error, *FString::Printf(TEXT("InsertRowsIntoTable - database '%s' is not registered."), *DatabaseName));
		return;
	}

	sqlite3* db = nullptr;
	if (sqlite3_open(TCHAR_TO_UTF8(**Filename), &db) != SQLITE_OK)
	{
		LOGSQLITE(Error, *FString::Printf(TEXT("InsertRowsIntoTable - DB Open failed: %s"),
			db != nullptr ? *FString(UTF8_TO_TCHAR(sqlite3_errmsg(db))) : TEXT("unknown error")));
		sqlite3_close(db);
		return;
	}

	const FString quotedTableName = SQLiteQuoting::QuoteIdentifier(TableName);

	// Each row is its own statement (rows may name different columns) and, as before,
	// a failing row is logged and does not stop the remaining rows.
	for (const FSQLiteTableRowSimulator& row : rowsOfFields)
	{
		if (row.rowsOfFields.Num() == 0)
		{
			continue;
		}

		TArray<FString> columns;
		TArray<FString> placeholders;
		for (int32 i = 0; i < row.rowsOfFields.Num(); i++)
		{
			columns.Add(SQLiteQuoting::QuoteIdentifier(row.rowsOfFields[i].FieldName));
			placeholders.Add(FString::Printf(TEXT("?%d"), i + 1));
		}

		const FString query = FString::Printf(TEXT("INSERT INTO %s (%s) VALUES (%s);"),
			*quotedTableName, *FString::Join(columns, TEXT(", ")), *FString::Join(placeholders, TEXT(", ")));

		sqlite3_stmt* statement = nullptr;
		int32 rc = sqlite3_prepare_v2(db, TCHAR_TO_UTF8(*query), -1, &statement, nullptr);

		// Values are bound, never spliced. Non-TEXT values are bound as text too and take the
		// column's numeric affinity, except the literal NULL, which binds an SQL NULL.
		for (int32 i = 0; rc == SQLITE_OK && i < row.rowsOfFields.Num(); i++)
		{
			const FSQLiteTableField& field = row.rowsOfFields[i];
			if (!field.FieldType.Equals(TEXT("TEXT")) && field.FieldValue.Equals(TEXT("NULL"), ESearchCase::IgnoreCase))
			{
				rc = sqlite3_bind_null(statement, i + 1);
			}
			else
			{
				FTCHARToUTF8 valueUtf8(*field.FieldValue);
				rc = sqlite3_bind_text(statement, i + 1, valueUtf8.Get(), valueUtf8.Length(), SQLITE_TRANSIENT);
			}
		}

		if (rc == SQLITE_OK)
		{
			rc = sqlite3_step(statement);
		}

		if (rc != SQLITE_DONE)
		{
			LOGSQLITE(Warning, *FString::Printf(TEXT("InsertRowsIntoTable - insert into '%s' failed: %s"),
				*TableName, UTF8_TO_TCHAR(sqlite3_errmsg(db))));
		}

		sqlite3_finalize(statement);
	}

	sqlite3_close(db);
}

//--------------------------------------------------------------------------------------------------------------

SQLiteQueryResult USQLiteDatabase::RunQueryAndGetResults(FString DatabaseName, FString Query)
{
	SQLiteQueryResult result;

	sqlite3* db = nullptr;
	int32 sqlReturnCode = 0;
	int32* sqlReturnCode1 = &sqlReturnCode;
	sqlite3_stmt* preparedStatement = nullptr;

	PrepareStatement(&DatabaseName, &Query, &db, &sqlReturnCode1, &preparedStatement);
	sqlReturnCode = *sqlReturnCode1;

	if (sqlReturnCode != SQLITE_OK)
	{
		FString error = "SQL error: " + FString(db != nullptr ? UTF8_TO_TCHAR(sqlite3_errmsg(db)) : TEXT("database not available"));
		LOGSQLITE(Error, *error);
		LOGSQLITE(Error, *FString::Printf(TEXT("The attempted query was: %s"), *Query));
		result.ErrorMessage = error;
		result.Success = false;
		sqlite3_finalize(preparedStatement);
		sqlite3_close(db);
		return result;
	}

	//////////////////////////////////////////////////////////////////////////
	// Get and assign the data
	//////////////////////////////////////////////////////////////////////////

	TArray<SQLiteResultValue> resultRows;

	if (preparedStatement == nullptr)
	{
		// Empty or comment-only SQL prepares to no statement: nothing to run, no rows.
		sqlite3_close(db);
		result.Success = true;
		return result;
	}

	for (sqlReturnCode = sqlite3_step(preparedStatement);
		sqlReturnCode == SQLITE_ROW;
		sqlReturnCode = sqlite3_step(preparedStatement))
	{
		SQLiteResultValue row;

		LOGSQLITE(Verbose, TEXT("Query returned a result row."));
		int32 resultColumnCount = sqlite3_column_count(preparedStatement);
		for (int32 c = 0; c < resultColumnCount; c++)
		{
			int32 columnType = sqlite3_column_type(preparedStatement, c);
			const char* columnName = sqlite3_column_name(preparedStatement, c);
			FString columnNameStr = UTF8_TO_TCHAR(columnName);
			SQLiteResultField val;
			val.Name = columnNameStr;
			switch (columnType)
			{
			case SQLITE_INTEGER:
				val.Type = SQLiteResultValueTypes::Integer;
				val.IntValue = sqlite3_column_int64(preparedStatement, c);
				break;
			case SQLITE_TEXT:
				val.Type = SQLiteResultValueTypes::Text;
				val.StringValue = UTF8_TO_TCHAR(sqlite3_column_text(preparedStatement, c));
				break;
			case SQLITE_FLOAT:
				val.Type = SQLiteResultValueTypes::Float;
				val.DoubleValue = sqlite3_column_double(preparedStatement, c);
				break;
			case SQLITE_NULL:
				// Kept in the row so callers can see the column; ToString() yields "".
				val.Type = SQLiteResultValueTypes::Null;
				break;
			default:
				val.Type = SQLiteResultValueTypes::UnsupportedValueType;
			}

			if (val.Type != SQLiteResultValueTypes::UnsupportedValueType)
			{
				row.Fields.Add(val);
			}
		}

		resultRows.Add(row);
	}

	// Stepping stops on SQLITE_DONE when all rows were read; anything else is an error
	// (constraint violation, busy, I/O, ...) and must not be reported as success.
	result.Success = sqlReturnCode == SQLITE_DONE;
	if (!result.Success)
	{
		result.ErrorMessage = "SQL error: " + FString(UTF8_TO_TCHAR(sqlite3_errmsg(db)));
		LOGSQLITE(Error, *result.ErrorMessage);
		LOGSQLITE(Error, *FString::Printf(TEXT("The attempted query was: %s"), *Query));
	}

	//////////////////////////////////////////////////////////////////////////
	// Release the statement and close the connection
	//////////////////////////////////////////////////////////////////////////

	sqlite3_finalize(preparedStatement);
	sqlite3_close(db);

	result.Results = resultRows;
	return result;

}

//--------------------------------------------------------------------------------------------------------------

void USQLiteDatabase::AssignResultsToObjectProperties(const SQLiteResultValue& ResultValue, UObject* ObjectToPopulate)
{
	auto propertyMap = CollectProperties(ObjectToPopulate);
	for (const SQLiteResultField& field : ResultValue.Fields)
	{
		if (propertyMap.Contains(field.Name))
		{
			FProperty* targetProperty = propertyMap[field.Name];

			if (field.Type == SQLiteResultValueTypes::Null)
			{
				// No UE property type can hold "no value": leave the property as it was.
				LOGSQLITE(Verbose, *FString::Printf(TEXT("Property '%s' left unchanged, the value is NULL"), *field.Name));
			}

			else if (field.Type == SQLiteResultValueTypes::Integer)
			{
				FInt64Property* int64prop = nullptr;
				FIntProperty* int32prop = nullptr;
				FInt16Property* int16prop = nullptr;
				FInt8Property* int8prop = nullptr;
				FBoolProperty* boolProp = nullptr;

				if ((int64prop = CastField<FInt64Property>(targetProperty)) != nullptr)
				{
					int64prop->SetPropertyValue_InContainer(ObjectToPopulate, field.IntValue);
					LOGSQLITE(Verbose, *FString::Printf(TEXT("Property '%s' was set to '%lld'"), *field.Name, field.IntValue));
				}
				else if ((int32prop = CastField<FIntProperty>(targetProperty)) != nullptr)
				{
					int32prop->SetPropertyValue_InContainer(ObjectToPopulate, (int32)field.IntValue);
					LOGSQLITE(Verbose, *FString::Printf(TEXT("Property '%s' was set to '%lld'"), *field.Name, field.IntValue));
				}
				else if ((int16prop = CastField<FInt16Property>(targetProperty)) != nullptr)
				{
					int16prop->SetPropertyValue_InContainer(ObjectToPopulate, (int16)field.IntValue);
					LOGSQLITE(Verbose, *FString::Printf(TEXT("Property '%s' was set to '%lld'"), *field.Name, field.IntValue));
				}
				else if ((int8prop = CastField<FInt8Property>(targetProperty)) != nullptr)
				{
					int8prop->SetPropertyValue_InContainer(ObjectToPopulate, (int8)field.IntValue);
					LOGSQLITE(Verbose, *FString::Printf(TEXT("Property '%s' was set to '%lld'"), *field.Name, field.IntValue));
				}
				else if ((boolProp = CastField<FBoolProperty>(targetProperty)) != nullptr)
				{
					boolProp->SetPropertyValue_InContainer(ObjectToPopulate, field.IntValue > 0);
					LOGSQLITE(Verbose, *FString::Printf(TEXT("Property '%s' was set to '%lld'"), *field.Name, field.IntValue));
				}
			}

			else if (field.Type == SQLiteResultValueTypes::Float)
			{
				FDoubleProperty* doubleProp = nullptr;
				FFloatProperty* floatProp = nullptr;
				if ((doubleProp = CastField<FDoubleProperty>(targetProperty)) != nullptr)
				{
					doubleProp->SetPropertyValue_InContainer(ObjectToPopulate, field.DoubleValue);
					LOGSQLITE(Verbose, *FString::Printf(TEXT("Property '%s' was set to '%f'"), *field.Name, field.DoubleValue));
				}
				else if ((floatProp = CastField<FFloatProperty>(targetProperty)) != nullptr)
				{
					floatProp->SetPropertyValue_InContainer(ObjectToPopulate, (float)field.DoubleValue);
					LOGSQLITE(Verbose, *FString::Printf(TEXT("Property '%s' was set to '%f'"), *field.Name, field.DoubleValue));
				}
			}

			else if (field.Type == SQLiteResultValueTypes::Text)
			{
				FStrProperty* strProp = nullptr;
				if ((strProp = CastField<FStrProperty>(targetProperty)) != nullptr)
				{
					strProp->SetPropertyValue_InContainer(ObjectToPopulate, field.StringValue);
					LOGSQLITE(Verbose, *FString::Printf(TEXT("Property '%s' was set to '%s'"), *field.Name, *field.StringValue.Mid(0, 64)));
				}
			}

		}
	}
}

//--------------------------------------------------------------------------------------------------------------
