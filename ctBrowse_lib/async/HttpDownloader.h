#pragma once
#include "ctb/ctb.h"

#include "ctb/CredentialWrapper.h"
#include "ctb/tables/table_data.h"

#include <asio/any_io_executor.hpp>
#include <asio/associated_executor.hpp>
#include <asio/async_result.hpp>
#include <asio/dispatch.hpp>
#include <glaze/net/http_router.hpp>

#include <expected>
#include <memory>
#include <string_view>


namespace glz
{
   class http_client;
}

namespace ctb::async
{

   class IoManager;

   /// @brief Asynchronously downloads files (table data, image labels) from CT website
   ///
   /// This class can run on a caller-provided asio executor, or if one is not provided
   /// a private executor running on a background thread will be used. Instances of this
   /// object must outlive the HTTP requests they execute, because they are stateful
   /// even when using an externally-provided executor.
   ///
   class HttpDownloader
   {
   public:
      using HttpHeaders = glz::http_headers;
      using HttpResult  = std::expected<glz::response, std::error_code>;


      /// @brief construct an HttpDownloader
      /// @param executor - if supplied, will be used to run HTTP requests. Otherwise a private
      ///                   executor running on a background thread will be used.
      explicit HttpDownloader(asio::any_io_executor executor = asio::any_io_executor());


      /// @brief asynchronous HTTP GET using an asio completion token (use_awaitable, exec::asio::use_sender, a callback, etc.)
      ///
      /// The completion handler is invoked through its associated executor (or this object's executor if it has none).
      ///
      /// The underlying glaze request can't be canceled. Cancellation isn't supported on purpose: completing early would let
      /// callers assume the request is finished while glaze still references this object's internals.
      /// @param url - the url to send the GET request to
      /// @param headers - headers to send with the request
      /// @param token - asio completion token
      template<asio::completion_token_for<void(HttpResult)> TokenT>
      auto asyncGet(std::string url, HttpHeaders headers, TokenT&& token)
      {
         return asio::async_initiate<TokenT, void(HttpResult)>(
            [this](auto handler, std::string url, HttpHeaders headers)
            {
               auto handler_ex = asio::get_associated_executor(handler, m_executor);
               asyncGetImpl(url,
                             headers,
                             [handler = std::move(handler), handler_ex](HttpResult result) mutable
                             {
                                asio::dispatch(handler_ex,
                                               [handler = std::move(handler), result = std::move(result)]() mutable
                                               {
                                                  std::move(handler)(std::move(result));
                                               });
                             });
            },
            std::forward<TokenT>(token),
            std::move(url),
            std::move(headers));
      }

      /// @brief Download a Table CSV file from CellarTracker.com, using an asio completion token
      ///
      /// The request URL is built immediately, so cred doesn't need to outlive this call. Same cancellation caveat as
      /// asyncGet(): the request can't be canceled once started.
      /// @param table - the table to download
      /// @param cred  - credentials to use
      /// @param token - asio completion token (use_awaitable, exec::asio::use_sender, a callback, etc.)
      template<asio::completion_token_for<void(HttpResult)> TokenT>
      auto asyncDownloadTable(TableId table, const CredentialWrapper& cred, TokenT&& token)
      {
         return asyncGet(buildTableUrl(table, cred), {}, std::forward<TokenT>(token));
      }

      ~HttpDownloader();
      HttpDownloader(HttpDownloader&&)                = default;
      HttpDownloader& operator=(HttpDownloader&&)     = delete;
      HttpDownloader(const HttpDownloader&)           = delete;
      HttpDownloader& operator=(const HttpDownloader) = delete;

   private:
      using HttpResultCallback = std::move_only_function<void(HttpResult)>;

      /// @brief starts an HTTP GET via the glaze client, delivering the result to callback (on the io thread).
      ///
      /// Implements the actual glaze calls for asyncGet(), keeps glaze dependency out of header.
      void asyncGetImpl(std::string_view url, const HttpHeaders& headers, HttpResultCallback callback);

      /// @brief builds the CellarTracker download URL for the specified table
      [[nodiscard]] static auto buildTableUrl(TableId table, const CredentialWrapper& cred) -> std::string;

      // We may or may not run our own io_context in background thread depending on whether
      // this object was initialized with an external executor or not.
      using ContextPtr = std::unique_ptr<IoManager>;
      ContextPtr m_ctx{};

      // these need to be declared after m_ctx because of init order.
      asio::any_io_executor      m_executor;
      indirect<glz::http_client> m_client;
   };

}   // namespace ctb::async
