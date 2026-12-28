/*********************************************************************
 * @file       pipeline_steps.h
 *
 * @brief      Domain-specific building blocks for the CellarTracker async pipelines (HTTP response validation, table
 *             conversion, label files, result callbacks).
 *
 * @copyright  Copyright © 2025 Jeff Kohn. All rights reserved.
 *********************************************************************/
#pragma once

#include "async/HttpDownloader.h"
#include "async/asio_bridge.h"
#include "async/stdexec_helpers.h"
#include "ctb/ctb.h"
#include "ctb/utility.h"
#include "ctb/utility_http.h"

#include <external/HttpStatusCodes.h>
#include <stdexec/execution.hpp>

#include <exception>
#include <expected>
#include <string>
#include <utility>


namespace ctb::async
{

   /// @brief checks an CellarTracker HTTP response for errors and throws them as Error exceptions
   /// @return the response object from the HttpResult if validation passed
   /// @throw ctb::Error if validation fails
   inline auto validateHttpResponse(const HttpDownloader::HttpResult response) noexcept(false) -> HttpDownloader::HttpResult::value_type
   {
      if (!response)
      {
         auto&& error = response.error();
         throw ctb::Error{ error.value(), error.message(), Error::Category::NetworkError };
      }

      if (HttpStatus::isSuccessful(response->status_code))
      {
         // response indicates success, but we need to check if the response contains
         // an error message since CT returns an HTML <body> for auth errors instead of HTTP status code.
         if (response->response_body.starts_with(constants::ERR_STR_INVALID_CELLARTRACKER_LOGON))
         {
            throw ctb::Error{
               HttpStatus::toInt(HttpStatus::Code::Unauthorized),
               constants::ERROR_STR_AUTHENTICATION_FAILED,
               Error::Category::AuthenticationError,
            };
         }
      }
      else
      {
         // we received a response, but result code didn't indicate success.
         auto status_msg = HttpStatus::reasonPhrase(response->status_code);

         SPDLOG_DEBUG("HTTP Request received unexpected response: {} - {}. Body starts with {}...",
                      response->status_code,
                      status_msg,
                      response->response_body.substr(0, 128));   // NOLINT

         throw ctb::Error{ response->status_code, status_msg, Error::Category::NetworkError };
      }
      return *response;
   }


   /// @brief  Converts a glz::response into a RawTableData object
   inline auto createRawTableFromResponse(HttpDownloader::HttpResult::value_type response, TableId table_id) -> RawTableData
   {
      std::string content_type_header{};
      if (auto it = response.response_headers.find(ctb::headers::CONTENT_TYPE_KEY); it != response.response_headers.end())
      {
         content_type_header = it->value;
      }
      // we got a table (or some sort of body), package the result.
      return RawTableData{ .data        = move(response.response_body),
                           .table_id    = table_id,
                           .data_format = DataFormatId::csv,
                           .encoding    = getTextEncodingFromHeader(content_type_header).value_or(TextEncoding::ANSI) };
   }


   /// @brief convert the RawTableData to UTF8 text (if it isn't already)
   inline auto convertTableToUtf8(RawTableData table_data) -> RawTableData
   {
      // short-circuit check
      if (table_data.encoding == TextEncoding::UTF8) return table_data;

      auto maybe_utf8_text = toUTF8(table_data.data, table_data.encoding);
      if (maybe_utf8_text)
      {
         table_data.data.swap(*maybe_utf8_text);
         table_data.encoding = TextEncoding::UTF8;
      }
      return table_data;
   }


   /// @brief Sender that reports an error to an expected-style result callback on the specified scheduler, without
   ///        allowing exceptions to escape.
   ///
   /// The exception is converted with packageError() and passed to the callback as std::unexpected{ ctb::Error }.
   /// Like any scheduler hop, the callback is skipped if a stop has been requested (see sndInvokeNoThrow()).
   template<typename SchedulerT, typename CallbackT>
   [[nodiscard]] auto safeErrorCallback(SchedulerT scheduler, CallbackT&& callback, std::exception_ptr ep) noexcept
   {
      return sndInvokeNoThrow(std::move(scheduler),
                              [cb_func = std::forward<CallbackT>(callback)](std::exception_ptr error_ptr) mutable
                              {
                                 auto error = packageError(error_ptr);
                                 SPDLOG_DEBUG(error.formattedMessage());
                                 cb_func(std::unexpected{ move(error) });
                              },
                              std::move(ep));
   }


   inline std::string buildLabelFilename(uint64_t wine_id)
   {
      // we may want to support multiple images per wine in the future, but for now there will just be the one.
      constexpr auto image_num = 1;
      return ctb::format(constants::FMT_LABEL_IMAGE_FILENAME, wine_id, image_num);
   }


   inline auto buildLabelPath(const fs::path& cache_folder, uint64_t wine_id) -> fs::path
   {
      return cache_folder / buildLabelFilename(wine_id);
   }


   /// @brief  Represents the contents of a file retrieved from the headless browser's cache.
   //
   struct HttpFileContents
   {
      std::string original_url{};
      std::string content{};
      bool        base64_encoded{ true };
   };


   /// @brief Retrieve the contents of a resource returned by Page.getResourceContent CDP command.
   ///
   /// File will be decoded if it's base64-encoded, otherwise the contents will be transferred
   /// directly to the return value.
   [[nodiscard]] inline Buffer decodeResourceContents(const HttpFileContents& file_contents)
   {
      if (file_contents.base64_encoded)
      {
         return base64Decode(file_contents.content);
      }
      const auto* data_ptr =
         reinterpret_cast<const std::byte*>(file_contents.content.data());   // NOLINT [cppcoreguidelines-pro-type-reinterpret-cast]
      return Buffer{ data_ptr, data_ptr + file_contents.content.size() };    // NOLINT [cppcoreguidelines-pro-bounds-pointer-arithmetic]
   }

}   // namespace ctb::async
