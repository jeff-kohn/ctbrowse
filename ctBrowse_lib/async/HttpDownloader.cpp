#include "HttpDownloader.h"
#include "IoManager.h"

#include "ctb/utility_http.h"

#include <glaze/net/http_client.hpp>
#include <memory>
#include <openssl/ssl.h>
#include <utility>

namespace ctb::async
{
   using namespace asio;


   /// @brief construct an HttpDownloader
   /// @param executor - if supplied, will be used to run HTTP requests. Otherwise a private
   ///                   executor running on a background thread will be used.
   HttpDownloader::HttpDownloader(any_io_executor executor)
      : m_ctx{ executor ? nullptr : std::make_unique<IoManager>() },
        m_executor{ executor ? std::move(executor) : m_ctx->get_executor() },
        m_client{ std::in_place, m_executor }
   {
   }


   // needs to be here so impl members are complete types, only forward declared in header.
   HttpDownloader::~HttpDownloader() = default;


   // initiation for asyncGet(): defined here, where glaze's http_client is a complete type (see header).
   void HttpDownloader::asyncGetImpl(std::string_view url, const HttpHeaders& headers, HttpResultCallback callback)
   {
      m_client->get_async(url, headers,
                          [cbfunc = std::move(callback)](HttpResult result) mutable
                          {
                             if (result)   // NOLINT
                                SPDLOG_DEBUG("HttpDownloader HTTP request returned success. Status: {}", result->status_code);
                             else
                                SPDLOG_DEBUG("HttpDownloader HTTP request returned error - {}", result.error().message());

                             cbfunc(std::move(result));
                          });
   }


   auto HttpDownloader::buildTableUrl(TableId table, const CredentialWrapper& cred) -> std::string
   {
      auto table_name  = enum_to_string(table);
      auto data_format = enum_to_string(DataFormatId::csv);

      return ctb::format(
         constants::FMT_URL_CT_TABLE, percentEncode(cred.username()), percentEncode(cred.password()), data_format, table_name);
   }


}   // namespace ctb::async
