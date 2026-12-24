#include "HeadlessBrowser.h"
#include "async/pipeline_steps.h"

#include "ctb/json_serialization.h"
#include "ctb/utility_templates.h"

#include <asio/experimental/awaitable_operators.hpp>
#include <fmt/chrono.h>
#include <fmt/ranges.h>
#include <glaze/format/format_to.hpp>
#include <glaze/glaze_exceptions.hpp>
#include <asio/steady_timer.hpp>
#include <string_view>


namespace ctb
{
   // easier to use exceptions than constantly checking error codes when we're writing coroutines
   using std::move;
   using std::string;
   using std::string_view;


   constexpr auto MAX_CONNECT_RETRIES    = 10;
   constexpr auto INITIAL_CONNECT_DELAY  = std::chrono::milliseconds{ 10 };
   constexpr auto FMT_EDGE_HTTP_URL   = "http://127.0.0.1:{}/json/version";

   constexpr auto FMT_EDGE_ARGS = "--headless=new "
                                  "--remote-debugging-address=127.0.0.1 "
                                  "--no-first-run --no-default-browser-check --disable-sync "
                                  "--disable-blink-features=AutomationControlled "
                                  "--window-size=1720,1010 "
                                  "--remote-debugging-port={} "
                                  "--user-data-dir=\"{}\""sv;
   namespace
   {
      inline void throwIfError(string_view command_name, const BrowserMessage& response) noexcept(false)
      {
         if (response.error)
         {
            throw Error{ Error::Category::NetworkError, "{} failed. ({})", command_name, response.error->str };
         }
      }


      // retrieves the result member as a JsonPropMap. If the prop map contains an "error" param it will
      // be thrown as an Error.
      inline JsonPropMap getResultFromResponse(const BrowserMessage& msg) noexcept(false)
      {
         JsonPropMap results{};
         if (msg.result)
         {
            results = glz::ex::read_json<JsonPropMap>(msg.result->str);
            if (auto it = results.find(params::ERROR_TEXT); it != results.end())
            {
               throw ctb::Error{ asString(it->second), Error::Category::NetworkError };
            }
         }
         return results;
      }

      template<typename T>
      T getResultAs(const BrowserMessage& msg) noexcept(false)
      {
         if (msg.result)
         {
            T    t{};
            auto ec = glz::read_json(t, msg.result->str);
            if (ec)
            {
               throw Error{ Error::Category::ParseError, "Couldn't parse result from headless browser command response: {}",
                            glz::format_error(ec) };
            }
            return t;
         }
         throw Error{ "HeadlessBrowser couldn't parse empty result." };
      }

   }   // namespace


   HeadlessBrowser::Session::Session(HeadlessBrowser& browser, string session_id, std::string target_id)
      : m_browser{ &browser },
        m_session_id{ move(session_id) },
        m_target_id{ move(target_id) }
   {}


   HeadlessBrowser::Session::~Session() noexcept
   {
      try
      {
         // this object may not be valid if it was moved-from
         if (m_browser)
         {
            m_browser->postCloseSession(move(m_session_id), move(m_target_id));
         }
      }
      catch (...)
      {
         SPDLOG_DEBUG("HeadlessBrowser::Session::~Session caught exception closing session. {}", packageError().formattedMessage());
      }
   }


   HeadlessBrowser::Session::Session(Session&& other) noexcept
      : m_browser{ other.m_browser },
        m_session_id{ move(other.m_session_id) },
        m_target_id{ move(other.m_target_id) }
   {
      other.m_browser = nullptr;
   }


   HeadlessBrowser::HeadlessBrowser(ContextPtr io_ctx) : m_ctx{ io_ctx }, m_ws_client{ io_ctx }, m_http_client{ io_ctx->get_executor() }
   {
      setupHandlers();
   }


   HeadlessBrowser::~HeadlessBrowser() noexcept
   {
      try
      {
         // Call stop (indempotent) in case it wasn't already. Attempt to wait for everything to shutdown but don't allow a stuck op
         // to hang the whole app.
         stop();
         if (!waitIdle(SHUTDOWN_DRAIN_TIMEOUT))
         {
            log::warn("HeadlessBrowser background work didn't finish within {}, teardown may be unsafe.", SHUTDOWN_DRAIN_TIMEOUT);
         }
      }
      catch (...)
      {
         SPDLOG_DEBUG("HeadlessBrowser caught exception shutting down: {}", packageError().formattedMessage());
      }
   }


   bool HeadlessBrowser::waitIdle(std::chrono::milliseconds timeout) noexcept(false)
   {
      return m_tasks.waitIdle(timeout);
   }


   void HeadlessBrowser::start(string browser_path, string data_dir, int32_t port) noexcept(false)
   {
      if (m_status != Status::Stopped)
      {
         throw ctb::Error{ Error::Category::GeneralError, "HeadlessBrowser status is '{}', start() is not a valid operation.",
                           enum_to_string(m_status.load()) };
      }

      tryExpandEnvironmentVars(browser_path);
      tryExpandEnvironmentVars(data_dir);

      if (!fs::exists(browser_path))
      {
         throw ctb::Error{ Error::Category::FileError, "Couldn't launch headless web client, path \"{}\" does not exist.", browser_path };
      }
      if (!fs::exists(data_dir) and !createFolderPath(data_dir))
      {
         throw Error{ Error::Category::GeneralError,
                      "Couldn't launch headless web browser, data dir \"{}\" does not exist and could not be created.", data_dir };
      }

      // First we need to launch the browser process.
      m_browser_handles = getValueOrThrow(win32::createProcessJob(browser_path, ctb::format(FMT_EDGE_ARGS, port, data_dir)));
      m_status.store(Status::Starting);

      // Establish the websocket connection in the background.
      m_tasks.spawnCoro(
         *m_ctx,
         [this, url = ctb::format(FMT_EDGE_HTTP_URL, port)]
         {
            return coroConnect(url);   // not a coroutine lambda: url is copied into coroConnect's frame
         },
         "connect");
   }


   bool HeadlessBrowser::tryBeginShutdown() noexcept
   {
      auto current = m_status.load();
      while (current == Status::Starting or current == Status::Ready)
      {
         // On success this *writes* ShuttingDown. On failure it updates `current` to the latest status and we re-check,
         // e.g. if onWebSocketOpen() moved us from Starting to Ready on the io thread in the meantime.
         if (m_status.compare_exchange_weak(current, Status::ShuttingDown)) return true;
      }
      return false;
   }


   void HeadlessBrowser::stop()
   {
      // Make sure the actual shutdown task is only scheduled once no matter how many times stop() is called.
      if (tryBeginShutdown())
      {
         // Needs to run on the io thread, since that's the only thread allowed to touch our state. We use our
         // task scope to fire-and-forget the WS close message, which is NOT tracked by our scope so that it
         // doesn't get canceled before it can run when we call requestStop() below.
         m_tasks.spawn(async::sndPostWithoutCancellation(*m_ctx)
                          | stdexec::then(
                               [this]() noexcept
                               {
                                  doAsyncShutdown();
                               }),
                       "doAsyncShutdown");
      }

      // Cancel all tracked background work so that waitIdle() can complete.
      m_tasks.requestStop();
   }


   HeadlessBrowser::Status HeadlessBrowser::status() const
   {
      return m_status.load();
   }


   asio::awaitable<HeadlessBrowser::MaybeSession> HeadlessBrowser::coroCreateSession() noexcept(false)
   {
      // make sure we're on the io thread.
      co_await asio::dispatch(*m_ctx, asio::use_awaitable);

      string target_id = co_await coroCreateTarget();
      auto   session   = co_await coroAttachTarget(target_id);
      co_return session;
   }


   asio::awaitable<GetResourceResult> HeadlessBrowser::coroGetResource(std::string session_id,
                                                                       std::string frame_id,
                                                                       std::string url) noexcept(false)
   {
      co_await asio::dispatch(*m_ctx, asio::use_awaitable);

      JsonPropMap params{
         { params::FRAME_ID,   frame_id },
         { params::TARGET_URL, url      }
      };

      auto response = co_await coroSendCommand(commands::GET_RESOURCE_CONTENT, move(params), session_id);
      throwIfError(commands::GET_RESOURCE_CONTENT, response);

      co_return getResultAs<GetResourceResult>(response);
   }


   asio::awaitable<NavigateResult> HeadlessBrowser::coroNavigate(string session_id, string url) noexcept(false)
   {
      using namespace asio::experimental::awaitable_operators;

      co_await asio::dispatch(*m_ctx, asio::use_awaitable);

      // Subscribe to the page events we wait for below, but only for the duration of this call
      static constexpr std::array NAV_EVENTS{ events::PAGE_LOAD, events::PAGE_FRAME_NAVIGATED, events::PAGE_DOM_LOADED };
      getOrCreateEventHandler(session_id)->subscribeEvents(NAV_EVENTS);

      ScopeExit unsubscribe{ [this, &session_id]() noexcept
                             {
                                try
                                {
                                   // Don't use getOrCreateEventHandler()since the channel may already be gone and we
                                   // don't want to recreated it at this point.
                                   if (auto it = m_event_handlers.find(session_id); it != m_event_handlers.end() and it->second)
                                   {
                                      it->second->unSubscribeEvents(NAV_EVENTS);
                                   }
                                }
                                catch (...)   // NOLINT [bugprone-empty-catch] best effort; nothing useful to do on failure
                                {}
                             } };

      co_await coroEnablePageEvents(session_id);

      //JsonPropMap stealth_params{
      //   { params::SOURCE, std::string{ params::STEALTH_NAVIGATOR_NEW_DOC_SCRIPT } }
      //};
      //auto result = co_await coroSendCommand(commands::ADD_NEW_DOC_SCRIPT, stealth_params, session_id);
      auto result = co_await coroSendCommand(commands::SET_USER_AGENT, params::SET_USER_AGENT_PARAMS, session_id);

      // send the navigate command
      JsonPropMap params{
         { params::TARGET_URL, url }
      };
      auto nav_response = co_await coroSendCommand(commands::NAVIGATE_TO_URL, move(params), session_id);
      throwIfError("HeadlessBrowser::coroNavigate", nav_response);
      auto nav_result = getResultFromResponse(nav_response);


      // now wait for the events to fire that signify page has loaded enough for us to query the DOM.
      // PAGE_LOAD isn't sufficient because initial HTML may just be a small stub that runs JS
      // to populate the page, we need PAGE_DOM_LOADED to signify that DOM tree has been built. We also
      // use the PAGE_FRAME_NAVIGATED event to get the frame_id which is needed for retrieving resources
      // through the DOM.
      NavigateResult retval{ .session_id = session_id, .frame_id = asString(nav_result[params::FRAME_ID]) };
      bool           page_loaded = false;
      bool           dom_loaded  = false;

      while (retval.url.empty() || !page_loaded || !dom_loaded)
      {
         auto event_msg = co_await coroAwaitEvent(session_id);
         if (!event_msg.method.has_value() or !event_msg.params.has_value())
            throw Error{ "HeadlessBrowser received invalid event message." };

         if (event_msg.method.value() == events::PAGE_FRAME_NAVIGATED)
         {
            auto fid       = glz::get_as_json<string_view, "/frame/id">(event_msg.params->str);
            auto frame_url = glz::get_as_json<string_view, "/frame/url">(event_msg.params->str);
            if (fid and retval.frame_id == *fid)
            {
               retval.url = frame_url.value_or("");
               if (retval.url != url)
               {
                  SPDLOG_DEBUG(
                     "Warning: Page.navigate navigated to url ({}) that doesn't match original requested url ({})", retval.url, url);
               }
            }
         }
         else if (event_msg.method.value() == events::PAGE_DOM_LOADED)
         {
            dom_loaded = true;
            SPDLOG_DEBUG("Page.domContentEventFired event received for url {}", retval.url);
         }
         else
         {
            page_loaded = true;
            SPDLOG_DEBUG("Page.loadEventFired event received for url {}", retval.url);
         }
      }

      co_return retval;
   }


   asio::awaitable<HeadlessBrowser::EvalReturnValue> HeadlessBrowser::coroRuntimeEval(string session_id, string expression) noexcept
   {
      co_await asio::dispatch( *m_ctx, asio::use_awaitable);

      JsonPropMap params{
         { params::RETURN_BY_VAL, true             },
         { params::EXPRESSION,    move(expression) }
      };

      auto response = co_await coroSendCommand(commands::RUNTIME_EVAL, move(params), session_id);
      throwIfError(commands::RUNTIME_EVAL, response);

      auto eval_result = getResultAs<RuntimeEvalResult>(response);
      if (eval_result.result.value.starts_with("ERROR"))
      {
         co_return std::unexpected{
            Error{ eval_result.result.value, Error::Category::NetworkError }
         };
      }
      co_return eval_result;
   }


   void HeadlessBrowser::postCloseSession(string session_id, string target_id) noexcept
   {
      try
      {
         postCoro(
            [this, session_id = move(session_id), target_id = move(target_id)] mutable
            {
               m_event_handlers.erase(session_id);
               postCommand(commands::CLOSE_TARGET, { { params::TARGET_ID, move(target_id) } }, {});
            });
      }
      catch (...)   // NOLINT
      {
         SPDLOG_DEBUG("HeadlessBrowser caught an exception posting close-session command: {}", packageError().formattedMessage());
      }
   }


   asio::awaitable<BrowserMessage> HeadlessBrowser::coroSendCommand(string      command,
                                                                    JsonPropMap parameters,
                                                                    MaybeString session_id) noexcept(false)
   {
      return coroSendCommand(move(command), glz::raw_json(glz::ex::write_json(parameters)), move(session_id));
   }


   asio::awaitable<BrowserMessage> HeadlessBrowser::coroSendCommand(string        command,
                                                                    glz::raw_json parameters,
                                                                    MaybeString   session_id) noexcept(false)
   {
      co_await asio::dispatch(*m_ctx, asio::use_awaitable);

      co_return co_await asio::async_initiate<decltype(asio::use_awaitable), CommandSignature>(
         [this](auto handler, string command, glz::raw_json parameters, MaybeString session_id)
         {
            const uint32_t id = m_next_id++;

            // serialize before taking ownership of the handler, so a serialization failure propagates to the caller
            // without leaving an orphaned handler in the map.
            BrowserCommand msg{
               .id = static_cast<int32_t>(id), .method = move(command), .sessionId = move(session_id), .params = move(parameters)
            };
            auto json = glz::ex::write_json(msg);

            // map the completion handler to id so that we can look it up and complete it when the browser message comes back.
            //
            // This must happen BEFORE registering the cancellation handler: constructing the any_completion_handler
            // installs its own cancellation_state on the original handler's slot (replacing anything assigned there),
            // and exposes a proxy slot of its own. So the cancellation handler has to go on the stored handler's slot.
            auto& stored_handler = m_command_handlers[id];
            stored_handler       = move(handler);

            // If the awaiting coroutine is canceled (e.g. a stop request on the stdexec pipeline that co_spawned it), complete
            // the handler with operation_aborted instead of waiting for a response that may never arrive. Use post(), not
            // dispatch(): completeCommand() clears this slot, which must not happen while this handler is still executing.
            auto slot = asio::get_associated_cancellation_slot(stored_handler);
            if (slot.is_connected())
            {
               slot.assign(
                  [this, id](asio::cancellation_type type)
                  {
                     if (type == asio::cancellation_type::none) return;

                     asio::post(*m_ctx,
                                [this, id]
                                {
                                   completeCommand(id, asio::error::operation_aborted, {});
                                });
                  });
            }

            // send the message. response will come via onWebSocketMessage()
            m_ws_client.send(json);
         },
         asio::use_awaitable,
         move(command),
         move(parameters),
         move(session_id));
   }


   void HeadlessBrowser::postCommand(string command, JsonPropMap parameters, MaybeString session_id) noexcept
   {
      // capturing lambda coroutine is safe here: co_spawn keeps the lambda object alive in its entry-point frame for the
      // lifetime of the coroutine. Failures (including cancellation) are logged by m_tasks.
      m_tasks.spawnCoro(
         *m_ctx,
         [this, cmd = move(command), params = move(parameters),   // NOLINT [cppcoreguidelines-avoid-capturing-lambda-coroutines]
          id = move(session_id)]() mutable -> asio::awaitable<void>
         {
            (void)co_await coroSendCommand(move(cmd), move(params), move(id));
         },
         "postCommand");
   }


   void HeadlessBrowser::setupHandlers()
   {
      m_ws_client.on_open(std::bind_front(&HeadlessBrowser::onWebSocketOpen, this));
      m_ws_client.on_close(std::bind_front(&HeadlessBrowser::onWebSocketClose, this));
      m_ws_client.on_message(std::bind_front(&HeadlessBrowser::onWebSocketMessage, this));
      m_ws_client.on_error(std::bind_front(&HeadlessBrowser::onWebSocketError, this));
   }


   void HeadlessBrowser::onWebSocketOpen()
   {
      m_ws_open = true;

      auto expected = Status::Starting;
      if (m_status.compare_exchange_strong(expected, Status::Ready))
      {
         SPDLOG_DEBUG("HeadlessBrowser::onOpen - websocket connection established.");
         return;
      }

      // stop() was called while we were connecting. The shutdown sequence either already ran (and found no connection to
      // close) or will close it; close here too so a late connection never stays open. close() is idempotent.
      SPDLOG_DEBUG("HeadlessBrowser::onOpen - websocket connected after shutdown was requested (status {}), closing.",
                   enum_to_string(expected));
      m_ws_client.close();
   }


   void HeadlessBrowser::onWebSocketClose([[maybe_unused]] glz::ws_close_code code, [[maybe_unused]] string_view reason)
   {
      SPDLOG_DEBUG("HeadlessBrowser::onWebSocketClose - websocket connection closed.");
      onConnectionLost(asio::error::connection_aborted);
   }


   void HeadlessBrowser::onWebSocketMessage(string_view msg_text, glz::ws_opcode opcode)
   {
      if (opcode == glz::ws_opcode::text)
      {
         BrowserMessage msg{};
         auto           ec = glz::read_json(msg, msg_text);
         if (!ec)
         {
            dispatchMessage(msg);
         }
         else
         {
            SPDLOG_DEBUG("HeadlessBrowser message parse error: {}. Message: {}", glz::format_error(ec), msg_text);
            assert(false);
         }
      }
      else
      {
         SPDLOG_DEBUG("Unexpected opcode received in HeadlessBrowser::onMessage. Opcode: {}. Message: {}",
                      enum_to_string(opcode),
                      msg_text);
         assert(false);
      }
   }


   void HeadlessBrowser::onWebSocketError([[maybe_unused]] std::error_code ec)
   {
      SPDLOG_DEBUG("HeadlessBrowser::onError - {} ({})", ec.message(), ec.value());

      // glaze follows read/write errors on an open connection with on_close, which handles cleanup. An error while not
      // connected means the connection attempt itself failed, and no on_close will follow.
      if (!m_ws_open)
      {
         onConnectionLost(ec);
      }
   }


   BrowserEventsPtr& HeadlessBrowser::getOrCreateEventHandler(string_view session_id)
   {
      if (auto it = m_event_handlers.find(session_id); it != m_event_handlers.end())
      {
         return it->second;
      }
      // clang-format off

      return m_event_handlers.try_emplace(
         string{ session_id },
         std::make_shared<BrowserEvents>(m_ctx->get_executor(),
         string{ session_id })).first->second;

   }   // clang-format on


   void HeadlessBrowser::doAsyncShutdown() noexcept
   {
      try
      {
         if (m_ws_open)
         {
            // Best effort: ask the browser to exit cleanly so it can flush profile data (cookies etc.) to the data dir.
            // Sent as a raw frame with no completion handler, because the browser may drop the connection without
            // replying and nothing should wait on it. glaze sends frames in order, so this goes out before the close
            // frame. The job object kills the process regardless (see onConnectionLost()).
            const BrowserCommand msg{ .id     = static_cast<int32_t>(m_next_id++),
                                      .method = commands::CLOSE_BROWSER,
                                      .params = glz::raw_json{ std::string{ "{}" } } };
            m_ws_client.send(glz::ex::write_json(msg));
            m_ws_client.close();   // onWebSocketClose() -> onConnectionLost() runs when the connection actually closes
         }
         else
         {
            // Not connected yet (still starting), so there's no close handshake that would trigger cleanup.
            m_status.store(Status::Stopped);
            m_browser_handles = {};   // kill the browser process
         }
      }
      catch (...)
      {
         SPDLOG_DEBUG("HeadlessBrowser::doAsyncShutdown - error closing browser connection: {}", packageError().formattedMessage());
      }

      // Unblock everything that's waiting on the browser, whether or not the close handshake ever completes.
      failPendingCommands(asio::error::operation_aborted);
      closeEventChannels();
   }


   void HeadlessBrowser::onConnectionLost(std::error_code ec) noexcept
   {
      m_ws_open = false;
      m_status.store(Status::Stopped);
      m_browser_handles = {};   // kill the browser process if it's still running

      failPendingCommands(ec);
      closeEventChannels();
   }


   void HeadlessBrowser::closeEventChannels() noexcept
   {
      try
      {
         for (auto& [session_id, events] : m_event_handlers)
         {
            if (events) events->close();
         }
         m_event_handlers.clear();
      }
      catch (...)
      {
         SPDLOG_DEBUG("HeadlessBrowser::closeEventChannels - error closing event channels: {}", packageError().formattedMessage());
      }
   }


   asio::awaitable<void> HeadlessBrowser::coroConnect(string url)
   {
      // We need to use an HTTP GET to retrieve the WS endpoint and connect. The browser may not be listening yet right
      // after launch, so retry with a doubling delay. If m_tasks is stopped, the timer wait throws operation_aborted
      // and the coroutine exits; status checks catch the case where stop() happened while the GET was in flight.
      auto retry_delay = INITIAL_CONNECT_DELAY;
      for (int retries_left = MAX_CONNECT_RETRIES;; --retries_left)
      {
         Error error{};
         try
         {
            auto result = co_await m_http_client.asyncGet(url, {}, asio::use_awaitable);
            if (m_status.load() != Status::Starting)
            {
               SPDLOG_DEBUG("HeadlessBrowser::coroConnect - status changed to {} during connect, abandoning.", enum_to_string(m_status.load()));
               co_return;
            }

            auto response = async::validateHttpResponse(result).response_body;
            SPDLOG_DEBUG("Got HTTP GET response from browser: {}", response);
            JsonPropMap props{};
            glz::ex::read_json(props, response);

            auto ws_url = std::get<string>(props[params::WS_DEBUG_URL]);
            m_ws_client.connect(ws_url);
            co_return;
         }
         catch (...)
         {
            error = packageError();
         }

         // can't co_await inside a catch block, so retry handling happens out here.
         if (m_status.load() != Status::Starting) co_return;

         if (retries_left == 0)
         {
            // CAS so a concurrent stop() (ShuttingDown) isn't overwritten; its shutdown sequence handles cleanup instead.
            auto expected = Status::Starting;
            if (!m_status.compare_exchange_strong(expected, Status::Stopped)) co_return;

            m_browser_handles = {};   // kills edge if process hung
            SPDLOG_DEBUG("HeadlessBrowser couldn't establish connection with browser. {}", error.formattedMessage());
            co_return;
         }

         SPDLOG_DEBUG("Browser not ready, retrying in {}... ({} retries left)", retry_delay, retries_left);
         asio::steady_timer timer{ *m_ctx, retry_delay };
         co_await timer.async_wait(asio::use_awaitable);
         retry_delay *= 2;
      }
   }


   asio::awaitable<string> HeadlessBrowser::coroCreateTarget() noexcept(false)
   {
      // clang-format off
      auto response = co_await coroSendCommand(commands::CREATE_TARGET, JsonPropMap{ { params::TARGET_URL, std::string{ params::ABOUT_BLANK } } }, {});
      throwIfError(commands::CREATE_TARGET, response);
      // clang-format on

      auto result = glz::ex::read_json<CreateTargetResult>(response.result.value_or({}).str);
      SPDLOG_DEBUG("{} received targetId '{}'", commands::CREATE_TARGET, result.targetId);

      co_return result.targetId;
   }


   asio::awaitable<HeadlessBrowser::Session> HeadlessBrowser::coroAttachTarget(string target_id) noexcept(false)
   {
      JsonPropMap params{
         { params::TARGET_ID, target_id },
         { params::FLATTEN,   true      }
      };

      auto response = co_await coroSendCommand(commands::ATTACH_TARGET, move(params), {});
      throwIfError(commands::ATTACH_TARGET, response);

      auto result = glz::ex::read_json<AttachTargetResult>(response.result.value_or({}).str);
      SPDLOG_DEBUG("{} received targetId '{}'", commands::ATTACH_TARGET, result.sessionId);

      co_return Session{ *this, move(result.sessionId), move(target_id) };
   }


   asio::awaitable<void> HeadlessBrowser::coroEnablePageEvents(string session_id) noexcept(false)
   {
      auto response = co_await coroSendCommand(commands::ENABLE_PAGE_EVENTS, JsonPropMap{}, session_id);
      throwIfError(commands::ENABLE_PAGE_EVENTS, response);
      co_return;
   }


   asio::awaitable<void> HeadlessBrowser::coroEnableNetworkEvents(string session_id) noexcept(false)
   {
      auto response = co_await coroSendCommand(commands::ENABLE_NETWORK_EVENTS, JsonPropMap{}, session_id);
      throwIfError(commands::ENABLE_NETWORK_EVENTS, response);
      co_return;
   }


   asio::awaitable<BrowserMessage> HeadlessBrowser::coroAwaitEvent(string_view session_id) noexcept(false)
   {
      if (auto it = m_event_handlers.find(session_id); it != m_event_handlers.end())
      {
         co_return co_await it->second->coroAwaitEvent();
      }
      throw ctb::Error{};
   }


   void HeadlessBrowser::postCoro(std::move_only_function<void()> func)
   {
      m_tasks.spawnCoro(
         *m_ctx,
         [func = move(func)]() mutable -> asio::awaitable<void>   // NOLINT [cppcoreguidelines-avoid-capturing-lambda-coroutines]
         {
            func();
            co_return;
         },
         "postCoro");
   }


   void HeadlessBrowser::dispatchMessage(BrowserMessage msg)
   {
      uint32_t id = static_cast<uint32_t>(msg.id.value_or(0));
      if (id > 0)
      {
         // this is a command response. If the command was already canceled there won't be a handler and the response is dropped.
         completeCommand(id, {}, move(msg));
      }
      else
      {
         // This is a browser event. Push it to the appropriate handling channel if we have one, discard otherwise.
         if (msg.sessionId.has_value())
         {
            if (auto it = m_event_handlers.find(msg.sessionId.value()); it != m_event_handlers.end())
            {
               it->second->postEvent(move(msg));
            }
         }
         else
         {
            SPDLOG_DEBUG("HeadlessBrowser::DispatchMessage received event {} with no registered handlers.", msg.method.value_or(""));
         }
      }
   }


   void HeadlessBrowser::completeCommand(uint32_t id, std::error_code ec, BrowserMessage msg)
   {
      auto it = m_command_handlers.find(id);
      if (it == m_command_handlers.end())
      {
         SPDLOG_DEBUG("HeadlessBrowser::completeCommand - no pending handler for command id {} (already completed or canceled).", id);
         return;
      }

      auto handler = move(it->second);
      m_command_handlers.erase(it);

      if (!handler)
      {
         SPDLOG_DEBUG(
            "HeadlessBrowser - completion handler for command id {} was not in a valid state, async operation cannot be completed.", id);
         return;
      }

      // the operation is finishing, so detach our cancellation handler before completing it.
      asio::get_associated_cancellation_slot(handler).clear();

      // Invoke from a new handler rather than inline: this unblocks the websocket read loop for normal responses, and asio
      // requires that a cancellation handler never invoke the completion handler directly.
      asio::post(*m_ctx,
                 [h = move(handler), ec, msg = move(msg)]() mutable
                 {
                    move(h)(ec, move(msg));
                 });
   }


   void HeadlessBrowser::failPendingCommands(std::error_code ec) noexcept
   {
      if (m_command_handlers.empty()) return;

      try
      {
         SPDLOG_DEBUG("HeadlessBrowser::failPendingCommands - failing {} pending command(s) with '{}'", m_command_handlers.size(), ec.message());

         // collect ids first, since completeCommand() modifies the map.
         auto ids = m_command_handlers | vws::keys | rng::to<std::vector>();
         for (auto id : ids)
         {
            completeCommand(id, ec, {});
         }
      }
      catch (...)
      {
         SPDLOG_DEBUG("HeadlessBrowser::failPendingCommands - error completing commands: {}", packageError().formattedMessage());
      }
   }
}   // namespace ctb


