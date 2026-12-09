#include <cmath>

#include <gtest/gtest.h>

#include "TimeSeriesData/ContentHash.hxx"
#include "TimeSeriesData/DB.hxx"
#include "TimeSeriesData/Serializers.hxx"
#include "TimeSeriesData/Tags.hxx"
#include "TimeSeriesData/ValueText.hxx"

using TimeSeriesLibrary::Series;
using TimeSeriesLibrary::SeriesRole;
using TimeSeriesLibrary::TimeSeriesData;

namespace
{
    TimeSeriesData makeSample()
    {
        TimeSeriesData data;
        data.UUID = "11111111-2222-3333-4444-555555555555";
        data.Name = "Sample exterior";
        data.Protected = true;
        data.Source = "Imported";
        data.series = {Series{SeriesRole::AirTemperature, {21.3, 21.1, 20.8}},
                         Series{SeriesRole::RelativeHumidity, {0.52, 0.55, 0.57}},
                         Series{SeriesRole::WindSpeed, {1.4, 1.7, 2.1}}};
        return data;
    }
}   // namespace

TEST(TestTimeSeriesData, StepsAndRoleQueries)
{
    const auto data{makeSample()};

    EXPECT_EQ(TimeSeriesLibrary::steps(data), 3U);
    EXPECT_TRUE(TimeSeriesLibrary::hasRole(data, SeriesRole::AirTemperature));
    EXPECT_FALSE(TimeSeriesLibrary::hasRole(data, SeriesRole::SolarIrradiance));

    const auto values{TimeSeriesLibrary::valuesForRole(data, SeriesRole::WindSpeed)};
    ASSERT_TRUE(values.has_value());
    EXPECT_NEAR(values->at(1), 1.7, 1e-9);

    const auto roles{TimeSeriesLibrary::providedRoles(data)};
    EXPECT_EQ(roles.size(), 3U);
}

TEST(TestTimeSeriesData, SeriesRoleStringsRoundTrip)
{
    const auto names{TimeSeriesLibrary::seriesRoleStrings()};
    EXPECT_EQ(names.size(), 12U);

    for(const auto & name : names)
    {
        const auto role{TimeSeriesLibrary::seriesRoleFromString(name)};
        EXPECT_EQ(TimeSeriesLibrary::seriesRoleToString(role), name);
    }
}

TEST(TestTimeSeriesData, DBSaveLoadRoundTrip)
{
    TimeSeriesLibrary::DB source;
    source.add(makeSample());

    const auto content{source.toString()};

    TimeSeriesLibrary::DB loaded;
    loaded.fromString(content);

    const auto record{loaded.getByUUID("11111111-2222-3333-4444-555555555555")};
    ASSERT_TRUE(record.has_value());
    EXPECT_EQ(record->Name, "Sample exterior");
    EXPECT_FALSE(record->ProjectName.has_value());
    EXPECT_TRUE(record->Protected);
    ASSERT_TRUE(record->Source.has_value());
    EXPECT_EQ(record->Source.value(), "Imported");
    ASSERT_EQ(record->series.size(), 3U);
    EXPECT_EQ(record->series[0].role, SeriesRole::AirTemperature);
    ASSERT_EQ(record->series[0].values.size(), 3U);
    EXPECT_NEAR(record->series[0].values[2], 20.8, 1e-9);
}

TEST(TestTimeSeriesData, ProjectNameRoundTrip)
{
    auto sample{makeSample()};
    sample.ProjectName = "Office model";

    TimeSeriesLibrary::DB source;
    source.add(sample);

    TimeSeriesLibrary::DB loaded;
    loaded.fromString(source.toString());

    const auto record{loaded.getByUUID(sample.UUID)};
    ASSERT_TRUE(record.has_value());
    ASSERT_TRUE(record->ProjectName.has_value());
    EXPECT_EQ(record->ProjectName.value(), "Office model");
}

TEST(TestTimeSeriesData, DeleteTemporaryRecords)
{
    auto temporary{makeSample()};
    temporary.UUID = "aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee";
    temporary.ProjectName = "Office model";

    TimeSeriesLibrary::DB database;
    database.add(makeSample());
    database.add(temporary);

    database.deleteTemporaryRecords();

    EXPECT_TRUE(database.getByUUID(makeSample().UUID).has_value());
    EXPECT_FALSE(database.getByUUID(temporary.UUID).has_value());
}

TEST(TestTimeSeriesData, DeleteRecordsWithProjectName)
{
    auto firstProject{makeSample()};
    firstProject.UUID = "aaaaaaaa-bbbb-cccc-dddd-eeeeeeeeeeee";
    firstProject.ProjectName = "Office model";

    auto secondProject{makeSample()};
    secondProject.UUID = "ffffffff-0000-1111-2222-333333333333";
    secondProject.ProjectName = "Warehouse model";

    TimeSeriesLibrary::DB database;
    database.add(makeSample());
    database.add(firstProject);
    database.add(secondProject);

    database.deleteRecordsWithProjectName("Office model");

    EXPECT_TRUE(database.getByUUID(makeSample().UUID).has_value());
    EXPECT_FALSE(database.getByUUID(firstProject.UUID).has_value());
    EXPECT_TRUE(database.getByUUID(secondProject.UUID).has_value());
}

TEST(TestTimeSeriesData, ContentUuidIsDeterministic)
{
    const auto first{TimeSeriesLibrary::contentUuid(makeSample())};
    const auto second{TimeSeriesLibrary::contentUuid(makeSample())};
    EXPECT_EQ(first, second);
    EXPECT_EQ(first.size(), 36U);
}

TEST(TestTimeSeriesData, ContentUuidIsPinned)
{
    // The literal is what the hasher produced before it was shared with the stable-UUID
    // utility. Datasets already in archives carry this UUID, so the value is a contract:
    // a refactor that moves it silently re-identifies every imported dataset.
    EXPECT_EQ(TimeSeriesLibrary::contentUuid(makeSample()), "bee1c22f-e0ef-8399-31ce-a9945b381369");
    // The fingerprint moved once, when the dataset lost its Color: an archive written before
    // that has its time series entries written again at the next save, which is harmless.
    EXPECT_EQ(TimeSeriesLibrary::datasetFingerprint(makeSample()), 9351151670870213826ULL);
}

TEST(TestTimeSeriesData, ContentUuidIgnoresEnvelopeAndSeriesOrder)
{
    auto data{makeSample()};
    const auto baseline{TimeSeriesLibrary::contentUuid(data)};

    data.Name = "Renamed";
    data.ProjectName = "Office model";
    data.Protected = false;
    EXPECT_EQ(TimeSeriesLibrary::contentUuid(data), baseline);

    std::swap(data.series[0], data.series[2]);
    EXPECT_EQ(TimeSeriesLibrary::contentUuid(data), baseline);
}

TEST(TestTimeSeriesData, ContentUuidChangesWithValues)
{
    auto data{makeSample()};
    const auto baseline{TimeSeriesLibrary::contentUuid(data)};

    data.series[0].values[0] += 0.1;
    EXPECT_NE(TimeSeriesLibrary::contentUuid(data), baseline);
}

TEST(TestTimeSeriesData, ContentUuidChangesWithAxis)
{
    auto data{makeSample()};
    const auto baseline{TimeSeriesLibrary::contentUuid(data)};

    data.axis.month = 2U;
    const auto shifted{TimeSeriesLibrary::contentUuid(data)};
    EXPECT_NE(shifted, baseline);

    data.axis.month = 1U;
    data.axis.stepSeconds = 1800.0;
    EXPECT_NE(TimeSeriesLibrary::contentUuid(data), baseline);
    EXPECT_NE(TimeSeriesLibrary::contentUuid(data), shifted);
}

TEST(TestTimeSeriesData, TimeAxisRoundTrip)
{
    auto sample{makeSample()};
    sample.axis = TimeSeriesLibrary::TimeAxis{
      .month = 3U, .day = 15U, .hour = 6U, .minute = 30U, .stepSeconds = 600.0};

    TimeSeriesLibrary::DB source;
    source.add(sample);
    const auto content{source.toString()};
    EXPECT_NE(content.find("<TimeAxis>"), std::string::npos);
    EXPECT_NE(content.find("<StepSeconds>600</StepSeconds>"), std::string::npos);

    TimeSeriesLibrary::DB loaded;
    loaded.fromString(content);
    const auto record{loaded.getByUUID(sample.UUID)};
    ASSERT_TRUE(record.has_value());
    EXPECT_EQ(record->axis, sample.axis);
}

TEST(TestTimeSeriesData, TimeAxisDefaultsWhenAbsent)
{
    // A dataset written before the axis existed: hourly from 1 January 00:00.
    const std::string content{"<TimeSeriesData><Version>1</Version><TimeSeries>"
                              "<UUID>old-record</UUID><Name>Legacy</Name><Protected>false</Protected>"
                              "<Series><Role>Air Temperature</Role><Values>1,2,3</Values></Series>"
                              "</TimeSeries></TimeSeriesData>"};

    TimeSeriesLibrary::DB loaded;
    loaded.fromString(content);
    const auto record{loaded.getByUUID("old-record")};
    ASSERT_TRUE(record.has_value());
    EXPECT_EQ(record->axis, TimeSeriesLibrary::TimeAxis{});
    EXPECT_EQ(TimeSeriesLibrary::startLabel(record->axis), "1 Jan 00:00");
    EXPECT_EQ(TimeSeriesLibrary::stepLabel(record->axis), "1 h");
}

TEST(TestTimeSeriesData, AxisLabels)
{
    const TimeSeriesLibrary::TimeAxis axis{
      .month = 12U, .day = 31U, .hour = 24U, .minute = 5U, .stepSeconds = 1800.0};
    EXPECT_EQ(TimeSeriesLibrary::startLabel(axis), "31 Dec 23:05");
    EXPECT_EQ(TimeSeriesLibrary::stepLabel(axis), "30 min");
    EXPECT_EQ(TimeSeriesLibrary::stepLabel({.stepSeconds = 90.0}), "90 s");
    EXPECT_EQ(TimeSeriesLibrary::stepLabel({.stepSeconds = 7200.0}), "2 h");
    EXPECT_EQ(TimeSeriesLibrary::stepLabel({.stepSeconds = std::vector<double>{900.0, 7200.0, 1800.0}}), "15 min to 2 h");

    EXPECT_NEAR(TimeSeriesLibrary::secondsIntoYear(1U, 1U, 0U, 0U), 0.0, 1e-9);
    EXPECT_NEAR(TimeSeriesLibrary::secondsIntoYear(2U, 1U, 0U, 0U), 31.0 * 86400.0, 1e-9);
    EXPECT_NEAR(TimeSeriesLibrary::secondsIntoYear(12U, 31U, 23U, 0U),
                TimeSeriesLibrary::secondsPerNominalYear() - 3600.0,
                1e-9);
}

TEST(TestTimeSeriesData, CalendarPositionCountsMonthDayAndHourFromOne)
{
    using TimeSeriesLibrary::calendarPositionError;
    EXPECT_FALSE(calendarPositionError(1U, 1U, 1U, 0U).has_value());
    EXPECT_FALSE(calendarPositionError(2U, 28U, 24U, 59U).has_value());
    EXPECT_FALSE(calendarPositionError(12U, 31U, 1U, 0U).has_value());

    EXPECT_EQ(calendarPositionError(0U, 1U, 1U, 0U).value_or(""),
              "month 0 is not 1..12: months count from 1, as a calendar and an EnergyPlus weather file count them");
    EXPECT_TRUE(calendarPositionError(13U, 1U, 1U, 0U).has_value());
    EXPECT_TRUE(calendarPositionError(1U, 0U, 1U, 0U).has_value());
    EXPECT_EQ(calendarPositionError(2U, 29U, 1U, 0U).value_or(""),
              "day 29 is not 1..28: days count from 1, and Feb has 28 days in the nominal year, which has no leap day");
    EXPECT_TRUE(calendarPositionError(4U, 31U, 1U, 0U).has_value());
    EXPECT_EQ(calendarPositionError(1U, 1U, 0U, 0U).value_or(""),
              "hour 0 is not 1..24: hours count from 1, as an EnergyPlus weather file counts them, hour 1 being 00:00 "
              "to 01:00");
    EXPECT_TRUE(calendarPositionError(1U, 1U, 25U, 0U).has_value());
    EXPECT_TRUE(calendarPositionError(1U, 1U, 1U, 60U).has_value());
}

TEST(TestTimeSeriesData, WarningsNameWhatARunDoesNotRefuse)
{
    using TimeSeriesLibrary::DatasetWarning;
    using TimeSeriesLibrary::DatasetWarningKind;
    TimeSeriesLibrary::TimeSeriesData data{.UUID = "given", .Name = "three cold hours"};
    data.series = {{TimeSeriesLibrary::SeriesRole::AirTemperature, {-5.0, -3.0, 0.0}},
                   {TimeSeriesLibrary::SeriesRole::RelativeHumidity, {0.80, 0.78, 0.75, 0.72}}};
    const auto found{TimeSeriesLibrary::datasetWarnings(data)};
    ASSERT_EQ(found.size(), 1U);
    EXPECT_EQ(found[0], (DatasetWarning{.kind = DatasetWarningKind::SeriesLengthsDiffer, .steps = 3U, .stated = 4U}));
    EXPECT_EQ(TimeSeriesLibrary::describeWarning(data, found[0]),
              "three cold hours: the series have from 3 to 4 values; a run takes 3 steps, as many as the shortest "
              "series has, and leaves the rest unread");

    data.axis.stepSeconds = std::vector<double>{900.0, 1800.0};
    const auto more{TimeSeriesLibrary::datasetWarnings(data)};
    ASSERT_EQ(more.size(), 2U);
    EXPECT_EQ(more[1], (DatasetWarning{.kind = DatasetWarningKind::StepLengthsDiffer, .steps = 3U, .stated = 2U}));
    const auto worded{TimeSeriesLibrary::describeWarnings(data)};
    ASSERT_EQ(worded.size(), 2U);
    EXPECT_EQ(worded[1],
              "three cold hours: the axis lists 2 step lengths for 3 steps: the last length is repeated for the rest");

    EXPECT_TRUE(TimeSeriesLibrary::datasetWarnings(makeSample()).empty());
    EXPECT_TRUE(TimeSeriesLibrary::describeWarnings(makeSample()).empty());
}

TEST(TestTimeSeriesData, ValuesByRoleAndByStep)
{
    using TimeSeriesLibrary::SeriesRole;
    TimeSeriesLibrary::TimeSeriesData data{.UUID = "given", .Name = "three uneven steps"};
    data.axis.stepSeconds = std::vector<double>{900.0, 900.0, 3600.0};
    data.series = {{SeriesRole::AirTemperature, {-5.0, -3.0, 0.0}},
                   {SeriesRole::RelativeHumidity, {0.80, 0.78, 0.75, 0.72}}};

    const auto byRole{TimeSeriesLibrary::valuesByRole(data)};
    EXPECT_EQ(byRole.at(SeriesRole::RelativeHumidity), (std::vector<double>{0.80, 0.78, 0.75, 0.72}));

    const auto bySteps{TimeSeriesLibrary::valuesByStep(data)};
    ASSERT_EQ(bySteps.size(), 3U);
    EXPECT_EQ(bySteps[2],
              (TimeSeriesLibrary::StepValues{.index = 2U,
                                             .begins = "1 Jan 00:30",
                                             .elapsedSeconds = 1800.0,
                                             .timestepSeconds = 3600.0,
                                             .values = {{SeriesRole::AirTemperature, 0.0},
                                                        {SeriesRole::RelativeHumidity, 0.75}}}));
    EXPECT_EQ(bySteps[0].begins, "1 Jan 00:00");
}

TEST(TestTimeSeriesData, HourOneIsMidnight)
{
    const TimeSeriesLibrary::TimeAxis midnight{};
    EXPECT_EQ(midnight.hour, 1U);
    EXPECT_EQ(TimeSeriesLibrary::clockHour(midnight), 0U);
    EXPECT_NEAR(TimeSeriesLibrary::startSecondsIntoYear(midnight), 0.0, 1e-9);
    EXPECT_EQ(TimeSeriesLibrary::startLabel(midnight), "1 Jan 00:00");
    EXPECT_EQ(TimeSeriesLibrary::axisAt(3600.0 * 5.0 + 1800.0),
              (TimeSeriesLibrary::TimeAxis{.month = 1U, .day = 1U, .hour = 6U, .minute = 30U}));
}

TEST(TestTimeSeriesData, AlignmentIssues)
{
    const auto exterior{makeSample()};
    auto interior{makeSample()};
    interior.Name = "Sample interior";
    EXPECT_TRUE(TimeSeriesLibrary::aligned(exterior, interior));
    EXPECT_TRUE(TimeSeriesLibrary::alignmentIssues({exterior, interior}).empty());
    EXPECT_TRUE(TimeSeriesLibrary::alignmentIssues({}).empty());

    auto shorter{makeSample()};
    shorter.Name = "One week";
    shorter.series[0].values.pop_back();
    EXPECT_FALSE(TimeSeriesLibrary::aligned(exterior, shorter));
    const auto byCount{TimeSeriesLibrary::alignmentIssues({exterior, interior, shorter})};
    ASSERT_EQ(byCount.size(), 3U);
    EXPECT_EQ(byCount[0], "Sample exterior: 1 Jan 00:00, step 1 h, 3 rows");
    EXPECT_EQ(byCount[2], "One week: 1 Jan 00:00, step 1 h, 2 rows");

    auto later{makeSample()};
    later.Name = "February";
    later.axis.month = 2U;
    const auto byStart{TimeSeriesLibrary::alignmentIssues({exterior, later})};
    ASSERT_EQ(byStart.size(), 2U);
    EXPECT_EQ(byStart[1], "February: 1 Feb 00:00, step 1 h, 3 rows");
}

TEST(TestTimeSeriesData, SeriesValueTextRoundTrip)
{
    const std::vector<double> values{21.3, -0.00042, 0.0, 98765.4321, 1e-9};

    const auto text{TimeSeriesLibrary::formatSeriesValues(values)};
    const auto parsed{TimeSeriesLibrary::parseSeriesValues(text)};

    ASSERT_EQ(parsed.size(), values.size());
    for(size_t index = 0U; index < values.size(); ++index)
    {
        EXPECT_NEAR(parsed[index], values[index], std::abs(values[index]) * 1e-6 + 1e-12);
    }

    EXPECT_TRUE(TimeSeriesLibrary::parseSeriesValues("").empty());
    EXPECT_TRUE(TimeSeriesLibrary::formatSeriesValues({}).empty());
}

TEST(TestTimeSeriesData, XMLCarriesCommaSeparatedValues)
{
    TimeSeriesLibrary::DB source;
    source.add(makeSample());

    const auto content{source.toString()};

    EXPECT_NE(content.find("<Values>21.3,21.1,20.8</Values>"), std::string::npos);
    EXPECT_EQ(content.find("<Value>"), std::string::npos);
}

TEST(TestTimeSeriesData, JSONRoundTripWithCommaSeparatedValues)
{
    TimeSeriesLibrary::DB source;
    source.add(makeSample());

    const auto content{source.toString(FileParse::FileFormat::JSON)};
    EXPECT_NE(content.find("21.3,21.1,20.8"), std::string::npos);

    TimeSeriesLibrary::DB loaded;
    loaded.fromString(content);

    const auto record{loaded.getByUUID("11111111-2222-3333-4444-555555555555")};
    ASSERT_TRUE(record.has_value());
    ASSERT_EQ(record->series.size(), 3U);
    ASSERT_EQ(record->series[0].values.size(), 3U);
    EXPECT_NEAR(record->series[0].values[2], 20.8, 1e-9);
}

TEST(TestTimeSeriesData, ContentUuidChangesWithStepLengths)
{
    auto data{makeSample()};
    const auto baseline{TimeSeriesLibrary::contentUuid(data)};

    data.axis.stepSeconds = std::vector<double>{3600.0, 1800.0, 3600.0};
    EXPECT_NE(TimeSeriesLibrary::contentUuid(data), baseline);
}

//! The axis's two forms reach the file, and the hash, exactly as the two fields they
//! replace did: these UUIDs and this text are what earlier releases produced, so no
//! dataset already saved changes its identity.
TEST(TestTimeSeriesData, StepFormsKeepTheirFileAndIdentity)
{
    using TimeSeriesLibrary::TimeAxis;
    const auto probe{[](const TimeAxis & axis) {
        return TimeSeriesLibrary::TimeSeriesData{
          .UUID = "probe",
          .Name = "probe",
          .axis = axis,
          .series = {{.role = TimeSeriesLibrary::SeriesRole::AirTemperature, .values = {1.0, 2.0, 3.0}}}};
    }};
    // 06:30 is hour 7, minute 30: the moment, not the hour's number, is hashed.
    const auto even{probe({.month = 3U, .day = 15U, .hour = 7U, .minute = 30U, .stepSeconds = 1800.0})};
    const auto uneven{probe({.month = 3U,
                             .day = 15U,
                             .hour = 7U,
                             .minute = 30U,
                             .stepSeconds = std::vector<double>{900.0, 1800.0, 3600.0}})};
    EXPECT_EQ(TimeSeriesLibrary::contentUuid(even), "43c0ee7d-28a3-e19f-19d3-bd5dfc96f48f");
    EXPECT_EQ(TimeSeriesLibrary::contentUuid(uneven), "6d73a981-e5da-021b-a194-aa6bf7225c4b");

    TimeSeriesLibrary::DB library;
    library.add(uneven);
    EXPECT_NE(library.toString().find("<StepSeconds>900</StepSeconds>\n\t\t\t<StepLengths>900,1800,3600</StepLengths>"),
              std::string::npos);
}

TEST(TestTimeSeriesData, StepLengthsRoundTripOnlyWhenUneven)
{
    auto even{makeSample()};
    TimeSeriesLibrary::DB evenSource;
    evenSource.add(even);
    EXPECT_EQ(evenSource.toString().find("<StepLengths>"), std::string::npos);

    auto uneven{makeSample()};
    uneven.axis.stepSeconds = std::vector<double>{600.0, 1200.0, 600.0};
    TimeSeriesLibrary::DB source;
    source.add(uneven);
    const auto content{source.toString()};
    EXPECT_NE(content.find("<StepLengths>600,1200,600</StepLengths>"), std::string::npos);

    TimeSeriesLibrary::DB loaded;
    loaded.fromString(content);
    const auto record{loaded.getByUUID(uneven.UUID)};
    ASSERT_TRUE(record.has_value());
    EXPECT_EQ(record->axis, uneven.axis);
    EXPECT_FALSE(TimeSeriesLibrary::evenlyStepped(record->axis));
    EXPECT_EQ(TimeSeriesLibrary::describeAxis(record.value()), "1 Jan 00:00, steps 10 min to 20 min, 3 rows");
}
