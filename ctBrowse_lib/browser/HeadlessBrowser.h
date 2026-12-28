#pragma once

#include "ctb/ctb.h"
#include "utility_win32.h"
#include "async/HttpDownloader.h"
#include "async/TaskScope.h"
#include "browser/BrowserEvents.h"
#include "browser/webclient_schema.h"

#include <asio/any_completion_handler.hpp>
#include <asio/awaitable.hpp>
#include <asio/io_context.hpp>
#include <glaze/net/websocket_client.hpp>

#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>


namespace ctb
{


   /// @brief Provides an async websocket interface for orchestrating a headless browser instance via Chrome Devtools Protocol.
   ///
   /// 
   ///
   /// This class is meant to be thread-locked to a single ASIO thread for asynchronous operation, and does not protect data members
   /// from concurrent access.
   ///
   /// This is a low-level class that implements asio coroutines that can be used as building blocks for more complex operations in a
   /// stdexec sender pipeline. The coroutine interface works better with the event-based websocket used for talking to the browser than
   /// stdexec pipelines. Unfortunately, the bidirectional websocket API that CDP implements is tedious and error prone, and a fucking
   /// terrible fit for structured concurrency, so this class is way more complicated than I'd like.
   ///
   /// Most of the public methods will throw an exception on failure and are marked as noexcept(false). If a method returns an expected<>
   /// for retry loops where failure is not unexpected, it will be marked as noexcept().
   ///
   class HeadlessBrowser   // NOLINT [cppcoreguidelines-special-member-functions]
   {
   public:
      using ContextPtr = std::shared_ptr<asio::io_context>;
      using WsClient   = glz::websocket_client;

      enum class Status : uint8_t
      {
         Unknown,
         Starting,
         Ready,
         ShuttingDown,
         Stopped,
      };


      /// @brief Initialize a HeadlessBrowser to run on the specified io_context
      /// @param io_ctx - thread-locked io_context
      ///
      /// This class does not protect its internal implementation from concurrent access since
      /// it is meant to run on a single-threaded context.
      explicit HeadlessBrowser(ContextPtr io_ctx);
      ~HeadlessBrowser() noexcept;


      /// @brief start the browser process.
      ///
      /// Launches the headless browser, retrieves the WS endpoint via HTTP GET, and establishes initial WS connection.
      /// This method is safe to call from any thread, but should only be called once. Calling it again will throw an exception
      void start(std::string browser_path, std::string data_dir, int32_t port) noexcept(false);
      

      /// @brief stop accepting requests and attempt to shut down the websocket and browser connection cleanly.
      ///
      /// Safe to call from any thread, repeated calls are safe. Schedules the shutdown sequence on the io thread
      /// Use waitIdle() to wait for it all to finish. Stopping is permanent: start() can't be used again afterward.
      void stop();


      /// @brief Returns the current status of the web client.
      Status status() const;


      /// @brief - RAII object that will tear down a browser tab/session on destruction.
      class Session
      {
      public:
         const std::string& sessionId() const
         {
            return m_session_id;
         }

         Session(Session&&) noexcept;
         ~Session() noexcept;

         // Move-only by construction. No assignment: a session is tied to one browser target for its whole lifetime.
         Session()                          = delete;
         Session& operator=(Session&&)      = delete;
         Session& operator=(const Session&) = delete;
         Session(const Session&)            = delete;

      private:
         friend class HeadlessBrowser;
         Session(HeadlessBrowser& browser, std::string session_id, std::string target_id);

         HeadlessBrowser* m_browser{};
         std::string      m_session_id{};   // CDP SessionID: identifies our attachment; routes commands and events
         std::string      m_target_id{};    // CDP TargetID: identifies the browser tab itself; used to close it
      };


      // result for coroCreateSession. Solves the problem of Session object not having default init or copy semantics. since ASIO/stdexec
      // async plumbing requires default-init in some paths for a result.
      using MaybeSession = std::optional<Session>;

      /// @brief creates a new target and session in the browser and returns the session so it can be used for additional commands on that target.
      [[nodiscard]] asio::awaitable<MaybeSession> coroCreateSession() noexcept(false);


      /// @brief retrieves a resource from the cache that was previously loaded by the specified frame
      /// @param session_id -
      /// @param frame_id 
      /// @param url 
      /// @return the requested resource's contents, which may or may not be base64-encoded.
      /// @throw ctb::Error if the contents could not be retrieved.
      [[nodiscard]] asio::awaitable<GetResourceResult> coroGetResource(std::string session_id,
                                                                       std::string frame_id,
                                                                       std::string url) noexcept(false);

      /// @brief Navigate to a web page and return once it is loaded.
      /// @param session_id - target session to use
      /// @param url  - url to navigate to
      /// @return  - the final URL that was loaded.
      /// @throw - ctb::Error if navigation or other error occurs
      [[nodiscard]] asio::awaitable<NavigateResult> coroNavigate(std::string session_id, std::string url) noexcept(false);


      using EvalReturnValue = std::expected<RuntimeEvalResult, ctb::Error>;

      /// @brief Use the DOM to evaluate a javascript expression
      /// @param session_id - target session to use
      /// @param expression - JS expression to evaluate
      /// @return 
      [[nodiscard]] asio::awaitable<EvalReturnValue> coroRuntimeEval(std::string session_id, std::string expression) noexcept;


      /// @brief close a session and its browser tab as a fire-and-forget async call
      ///
      /// Removes the session's event channel and sends Target.closeTarget for the tab. The browser then detaches the
      /// session (Target.detachedFromTarget).
      /// @param session_id - CDP SessionID returned by Target.attachToTarget (keys our event channels)
      /// @param target_id  - CDP TargetID returned by Target.createTarget (Target.closeTarget takes a TargetID)
      void postCloseSession(std::string session_id, std::string target_id) noexcept;


      /// @brief coroutine to send a command to the browser
      /// @param command    - the command name
      /// @param parameters - any parameters the command requires
      /// @param session_id - the session/target to use
      /// @return - asio awaitable
      [[nodiscard]] asio::awaitable<BrowserMessage> coroSendCommand(std::string command,
                                                                    JsonPropMap parameters,
                                                                    MaybeString session_id) noexcept(false);

      /// @brief coroutine to send a command to the browser
      /// @param command    - the command name
      /// @param parameters - any parameters the command requires
      /// @param session_id - the session/target to use
      /// @return - asio awaitable
      [[nodiscard]] asio::awaitable<BrowserMessage> coroSendCommand(std::string command,
                                                                    glz::raw_json parameters,
                                                                    MaybeString session_id) noexcept(false);

      /// @brief Fire-and-forget alternative to coroSendCommand()
      void postCommand(std::string command, JsonPropMap parameters, MaybeString session_id) noexcept;


      /// @brief retrieve an executor for the ASIO context this object is using.
      ///        can be used for co_spawn etc.
      auto getExecutor() const
      {
         return m_ctx->get_executor();
      }


      /// @brief blocks until all background work started by this object has finished, or until timeout.
      ///
      /// Does not request a stop; call stop() first. Must not be called from the io thread.
      /// @return true if all background work finished, false on timeout.
      [[nodiscard]] bool waitIdle(std::chrono::milliseconds timeout) noexcept(false);

   private:
      static constexpr auto SHUTDOWN_DRAIN_TIMEOUT = std::chrono::seconds{ 2 };

      // error_code is non-zero if the command was canceled or the connection was lost before a response arrived.
      // With use_awaitable a non-zero error_code is thrown as std::system_error, so co_await callers don't
      // need to check it.
      using CommandSignature  = void(std::error_code, BrowserMessage);
      using CompletionHandler = asio::any_completion_handler<CommandSignature>;
      using CmdHandlerMap     = std::unordered_map<uint32_t, CompletionHandler>;        // map command id to completion handler
      using EventHandlerMap   = std::map<std::string, BrowserEventsPtr, std::less<>>;   // map session id to event channel

      static constexpr glz::opts JSON_OPTS{ .skip_null_members = true };

      alignas(std::hardware_destructive_interference_size) std::atomic<Status> m_status{ Status::Stopped };

      // ordering matters for this first group
      ContextPtr               m_ctx;
      WsClient                 m_ws_client;
      win32::ProcessJobHandles m_browser_handles{};

      CmdHandlerMap            m_command_handlers{};   // for responses from WS commands
      EventHandlerMap          m_event_handlers{};     // for events fired
      async::HttpDownloader    m_http_client;
      uint32_t                 m_next_id{ 1 };
      bool                     m_ws_open{ false };     // io thread only: true while the websocket connection is open

      async::TaskScope         m_tasks{};             // Tracks all background work this object starts, so we can cleanly shut down.

      // sub-coroutines called by the public methods.
      [[nodiscard]] asio::awaitable<std::string>    coroCreateTarget() noexcept(false);
      [[nodiscard]] asio::awaitable<Session>        coroAttachTarget(std::string target_id) noexcept(false);
      [[nodiscard]] asio::awaitable<void>           coroEnablePageEvents(std::string session_id) noexcept(false);
      [[nodiscard]] asio::awaitable<void>           coroEnableNetworkEvents(std::string session_id) noexcept(false);
      [[nodiscard]] asio::awaitable<BrowserMessage> coroAwaitEvent(std::string_view session_id) noexcept(false);

      // WS event handling
      void setupHandlers();
      void onWebSocketOpen();
      void onWebSocketClose(glz::ws_close_code code, std::string_view reason);
      void onWebSocketMessage(std::string_view msg_text, glz::ws_opcode opcode);
      void onWebSocketError(std::error_code);

      /// @brief handles loss of the websocket connection (closed, or a connection attempt that failed). io thread only;
      ///        idempotent. Marks status Stopped, kills the browser process, and unblocks all waiting coroutines.
      void onConnectionLost(std::error_code ec) noexcept;

      /// @brief Get the event object for the given session, or create if it doesn't exist.
      /// @param session_id  - session id to get the events for.
      /// @return the requested event handler.
      BrowserEventsPtr& getOrCreateEventHandler(std::string_view session_id);

      /// @brief atomically moves status from Starting or Ready to ShuttingDown. Safe to call from any thread.
      /// @return true if this call made the transition (so it's responsible for running the shutdown sequence); false if
      ///         the browser was already shutting down or stopped.
      bool tryBeginShutdown() noexcept;

      /// @brief shutdown sequence, run once on the io thread (scheduled by the first stop() call).
      ///
      /// Sends a best-effort Browser.close and closes the websocket if connected (otherwise kills the browser process
      /// directly), then fails all pending commands and closes all event channels so waiting coroutines unwind.
      void doAsyncShutdown() noexcept;

      /// @brief closes and removes all event channels, so pending coroAwaitEvent() calls complete with an error.
      ///        io thread only.
      void closeEventChannels() noexcept;

      /// @brief retrieves the browser's WS endpoint via HTTP GET (with retries while the browser starts up) and then connects
      ///        the websocket. Runs as tracked background work in m_tasks; exits early if status leaves Starting.
      [[nodiscard]] asio::awaitable<void> coroConnect(std::string url);

      /// @brief fire-and-forget: runs func on the io thread as an asio coroutine tracked by m_tasks.
      ///
      /// func itself is an ordinary callable. If m_tasks has been stopped, func may not run at all.
      void postCoro(std::move_only_function<void()> func);
      void dispatchMessage(BrowserMessage msg);

      /// @brief completes (and removes) the pending command handler for the specified id, if there is one.
      ///
      /// Must be called on the io thread. Does nothing if the id isn't found, which makes it safe for late responses
      /// and repeated cancellations. The handler is invoked via post(), never inline.
      void completeCommand(uint32_t id, std::error_code ec, BrowserMessage msg);

      /// @brief completes all pending command handlers with the specified error. Must be called on the io thread.
      void failPendingCommands(std::error_code ec) noexcept;
   };


}   // namespace ctb


