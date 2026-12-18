#include "vietbrowser/browser/health/cache_files.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/time/time.h"
#include "chrome/browser/browsing_data/browsing_data_important_sites_util.h"
#include "chrome/browser/profiles/profile.h"
#include "components/browsing_data/content/conditional_cache_counting_helper.h"
#include "components/browsing_data/core/browsing_data_utils.h"
#include "content/public/browser/browsing_data_filter_builder.h"
#include "content/public/browser/browsing_data_remover.h"

namespace vietbrowser::health {

void CountCachedFiles(Profile* profile,
                      base::OnceCallback<void(CacheSize)> done) {
  // The helper behind Delete browsing data's CacheCounter. The counter itself
  // reports nothing when the count fails; the helper gives the error.
  browsing_data::ConditionalCacheCountingHelper::Count(
      profile->GetDefaultStoragePartition(), base::Time(), base::Time::Max(),
      base::BindOnce(
          [](base::OnceCallback<void(CacheSize)> done, bool upper_limit,
             int64_t size_or_error) {
            CacheSize size;
            if (size_or_error >= 0) {
              size.bytes = static_cast<uint64_t>(size_or_error);
              size.upper_limit = upper_limit;
            }
            std::move(done).Run(size);
          },
          std::move(done)));
}

void ClearCachedFiles(Profile* profile, base::OnceCallback<void(bool)> done) {
  // As Delete browsing data does with "Cached images and files" alone: the
  // cache data type, no origin type, and a filter that keeps nothing out.
  browsing_data_important_sites_util::Remove(
      content::BrowsingDataRemover::DATA_TYPE_CACHE, /*origin_mask=*/0,
      browsing_data::TimePeriod::ALL_TIME,
      content::BrowsingDataFilterBuilder::Create(
          content::BrowsingDataFilterBuilder::Mode::kPreserve),
      profile->GetBrowsingDataRemover(),
      base::BindOnce(
          [](base::OnceCallback<void(bool)> done, uint64_t failed_data_types) {
            std::move(done).Run(failed_data_types == 0);
          },
          std::move(done)));
}

}  // namespace vietbrowser::health
