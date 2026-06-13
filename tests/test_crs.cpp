#include <gtest/gtest.h>

#include "zrpc/crs.h"

namespace {

// value_or(-1) turns the optional into a plain int comparable with a literal,
// avoiding std::optional printing concerns in gtest assertions.
int EpsgOrNone(const zrpc::SpatialReference& s) { return s.EpsgCode().value_or(-1); }

}  // namespace

TEST(Crs, KnownCrsResolvesToExpectedEpsg) {
  EXPECT_EQ(EpsgOrNone(MakeSpatialReference(zrpc::KnownCrs::kWgs84LonLat)), 4326);
  EXPECT_EQ(EpsgOrNone(MakeSpatialReference(zrpc::KnownCrs::kWebMercator)), 3857);
  EXPECT_EQ(EpsgOrNone(MakeSpatialReference(zrpc::KnownCrs::kWgs84Ecef)), 4978);
  EXPECT_EQ(EpsgOrNone(MakeSpatialReference(zrpc::KnownCrs::kCgcs2000LonLat)), 4490);
}

TEST(Crs, KnownCrsAreValid) {
  EXPECT_TRUE(MakeSpatialReference(zrpc::KnownCrs::kWgs84LonLat).IsValid());
  EXPECT_TRUE(MakeSpatialReference(zrpc::KnownCrs::kWebMercator).IsValid());
  EXPECT_TRUE(MakeSpatialReference(zrpc::KnownCrs::kWgs84Ecef).IsValid());
  EXPECT_TRUE(MakeSpatialReference(zrpc::KnownCrs::kCgcs2000LonLat).IsValid());
}

TEST(Crs, UtmHelperProducesCorrectEpsg) {
  using zrpc::MakeSpatialReference;
  using zrpc::MakeUtmCrs;
  EXPECT_EQ(EpsgOrNone(MakeSpatialReference(MakeUtmCrs(50, true))), 32650);
  EXPECT_EQ(EpsgOrNone(MakeSpatialReference(MakeUtmCrs(50, false))), 32750);
}

TEST(Crs, UnknownEpsgIsInvalid) { EXPECT_FALSE(MakeSpatialReference(zrpc::Epsg{9999999}).IsValid()); }

TEST(Crs, DefinitionStringOverloadMatchesEpsg) {
  const auto s = zrpc::MakeSpatialReference(std::string_view{"EPSG:4326"});
  ASSERT_TRUE(s.IsValid());
  EXPECT_EQ(EpsgOrNone(s), 4326);
}

TEST(Crs, DefaultConstructedIsInvalid) { EXPECT_FALSE(zrpc::SpatialReference{}.IsValid()); }

TEST(Crs, ToWktIsNonEmptyForValid) {
  const auto s = MakeSpatialReference(zrpc::KnownCrs::kWgs84LonLat);
  ASSERT_TRUE(s.IsValid());
  EXPECT_FALSE(s.ToWkt().empty());
}
