/*  Copyright (c) MediaArea.net SARL. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license that can
 *  be found in the License.html file in the root of the source tree.
 */

#include "workerfiles.h"
#include "mainwindow.h"
#include "Common/FileRegistered.h"

#include "DatabaseUi.h"

#include <QString>
#include <QDir>
#include <QTimer>
#include <algorithm>

namespace MediaConch {

// Time between 2 checks of the files being analyzed, in milliseconds
static const int check_delay_min = 50;
static const int check_delay_max = 500;
static const int check_delay_daemon = 1000;

//***************************************************************************
// Constructor / Desructor
//***************************************************************************

//---------------------------------------------------------------------------
WorkerFiles::WorkerFiles(MainWindow* m) : QThread(), mainwindow(m), db(NULL), timer(new QTimer),
                                          file_index(0), to_delete_all(false)
{
    timer->setSingleShot(true);
    timer->moveToThread(this);
    connect(timer, SIGNAL(timeout()), this, SLOT(update_files_registered()), Qt::DirectConnection);
}

//---------------------------------------------------------------------------
WorkerFiles::~WorkerFiles()
{
    delete timer;
}

//---------------------------------------------------------------------------
void WorkerFiles::set_database(DatabaseUi* database)
{
    db = database;
}

//---------------------------------------------------------------------------
void WorkerFiles::run()
{
    timer->start(check_delay_min);
    exec();
    timer->stop();

    // Changes since the last check
    update_delete_files_registered();
    update_add_files_registered();
    update_update_files_registered();
}

//---------------------------------------------------------------------------
// To be called after each change, the thread is sleeping if there is no file being analyzed
void WorkerFiles::wake_up()
{
    // In the thread of the timer. A sooner check is not postponed, else there is no check while a lot of files are added
    QTimer::singleShot(0, timer, [this]()
    {
        if (!timer->isActive() || timer->interval() > check_delay_min)
            timer->start(check_delay_min);
    });
}

//***************************************************************************
// Functions
//***************************************************************************

//---------------------------------------------------------------------------
// False if other parameters are requested for the file
static bool is_same_request(const FileRegistered& a, const FileRegistered& b)
{
    return a.file_id == b.file_id && a.policy == b.policy && a.display == b.display && a.verbosity == b.verbosity
        && a.create_policy == b.create_policy && a.options == b.options;
}

//---------------------------------------------------------------------------
// Same file with other parameters, the results of the analysis are still the right ones
static FileRegistered* new_request(const FileRegistered& old, int policy)
{
    FileRegistered* fr = new FileRegistered(old);
    fr->options.clear();
    if (policy != old.policy)
    {
        fr->policy = policy;
        fr->policy_valid = false;
        fr->policy_has_info = false;
        fr->policy_has_warning = false;
        fr->policies_version = 0;
    }
    return fr;
}

//---------------------------------------------------------------------------
FileRegistered* WorkerFiles::get_file_registered_from_file(const std::string& file)
{
    FileRegistered* fr = NULL;
    working_files_mutex.lock();
    if (working_files.find(file) != working_files.end() && working_files[file])
        fr = new FileRegistered(*working_files[file]);
    working_files_mutex.unlock();
    return fr;
}

//---------------------------------------------------------------------------
FileRegistered* WorkerFiles::get_file_registered_from_id(long id)
{
    FileRegistered* fr = NULL;
    working_files_mutex.lock();
    std::map<std::string, FileRegistered*>::iterator it = working_files.begin();
    for (; it != working_files.end(); ++it)
    {
        if (!it->second)
            continue;

        if (it->second->file_id == id)
        {
            fr = new FileRegistered(*it->second);
            break;
        }
    }
    working_files_mutex.unlock();
    return fr;
}

//---------------------------------------------------------------------------
long WorkerFiles::get_id_from_registered_file(const std::string& file)
{
    long id = -1;
    working_files_mutex.lock();
    if (working_files.find(file) != working_files.end() && working_files[file])
        id = working_files[file]->file_id;
    working_files_mutex.unlock();
    return id;
}

//---------------------------------------------------------------------------
std::string WorkerFiles::get_filename_from_registered_file_id(long file_id)
{
    std::string filename;
    working_files_mutex.lock();
    std::map<std::string, FileRegistered*>::iterator it = working_files.begin();
    for (; it != working_files.end(); ++it)
    {
        if (!it->second)
            continue;

        if (it->second->file_id == file_id)
        {
            filename = it->second->filename;
            break;
        }
    }
    working_files_mutex.unlock();
    return filename;
}

//---------------------------------------------------------------------------
void WorkerFiles::get_registered_files(std::map<std::string, FileRegistered*>& files)
{
    working_files_mutex.lock();
    std::map<std::string, FileRegistered*>::iterator it = working_files.begin();
    for (; it != working_files.end(); ++it)
    {
        if (!it->second)
            continue;

        files[it->first] = new FileRegistered(*it->second);
    }
    working_files_mutex.unlock();
}

//---------------------------------------------------------------------------
int WorkerFiles::add_file_to_list(const std::string& file, const std::string& path,
                                  int policy, int display, int verbosity, bool fixer,
                                  bool force, bool create_policy, const std::vector<std::string>& options, std::string& err)
{
    std::string full_file(path);
#ifdef WINDOWS
    if (full_file.size() && full_file[full_file.size() - 1] != '/' && full_file[full_file.size() - 1] != '\\')
        full_file += "/";
#else
    if (full_file.length())
        full_file += "/";
#endif
    full_file += file;

    bool exists = false;
    FileRegistered *fr = NULL;
    working_files_mutex.lock();
    std::map<std::string, FileRegistered*>::iterator it = working_files.find(full_file);
    if (it != working_files.end() && it->second)
    {
        exists = true;
        bool same_options = true;
        for (size_t i = 0; i < it->second->options.size(); ++i)
        {
            size_t j = 0;
            for (; j < options.size(); ++j)
                if (options[j] == it->second->options[i])
                    break;

            if (j == options.size())
            {
                same_options = false;
                break;
            }
        }

        // nothing to do
        if (!force && !create_policy && same_options &&
            policy == it->second->policy && display == it->second->display
            && verbosity == it->second->verbosity)
        {
            working_files_mutex.unlock();
            return 0;
        }

        if (force)
        {
            fr = new FileRegistered;

            // Keep the old index for the same file
            fr->index = it->second->index;
            fr->file_id = it->second->file_id;
        }
        else
            fr = new_request(*it->second, policy);
    }
    else
        fr = new FileRegistered;
    working_files_mutex.unlock();

    if (!exists)
        fr->index = file_index++;

    fr->filename = file;
    fr->filepath = path;
    fr->policy = policy;
    fr->display = display;
    fr->verbosity = verbosity;
    fr->create_policy = create_policy;
    for (size_t i = 0; i < options.size(); ++i)
        fr->options.push_back(options[i]);
    fr->mil_version=mainwindow->mil_version();

    if (!force && exists)
    {
        to_update_files_mutex.lock();
        to_update_files[full_file] = new FileRegistered(*fr);
        to_update_files[full_file]->create_policy = false; // Done when the analysis is finished
        to_update_files_mutex.unlock();
    }

    working_files_mutex.lock();

    if (exists)
        delete working_files[full_file];
    working_files[full_file] = fr;
    working_files_mutex.unlock();

    if (!force && exists)
    {
        add_unfinished_file(full_file);
        return 0;
    }

    std::vector<std::string> vec;
    vec.push_back(full_file);

    int ret;
    std::vector<long> files_id;
    if ((ret = mainwindow->analyze(vec, fixer, force, options, files_id, err)) < 0)
    {
        mainwindow->set_str_msg_to_status_bar(err);
        return -1;
    }

    if (files_id.size() != 1)
    {
        err = "Internal error: analyze result is not correct, no id returned.";
        return -1;
    }

    working_files_mutex.lock();
    working_files[full_file]->file_id = files_id[0];
    FileRegistered* to_add = new FileRegistered(*working_files[full_file]);
    working_files_mutex.unlock();

    to_add_files_mutex.lock();
    to_add_files[full_file] = to_add;
    to_add_files_mutex.unlock();

    // Not before, the worker thread forgets the files without ID
    add_unfinished_file(full_file);
    return 0;
}

//---------------------------------------------------------------------------
int WorkerFiles::add_file_to_list(long id, const std::string& full_file, const std::string& filepath, const std::string& filename, std::string&)
{
    FileRegistered *fr = NULL;
    working_files_mutex.lock();
    if (working_files.find(full_file) != working_files.end() && working_files[full_file])
    {
        working_files_mutex.unlock();
        return 1;
    }
    else
        fr = new FileRegistered;
    working_files_mutex.unlock();

    // Keep the old index for the same file
    fr->file_id = id;
    fr->index = file_index++;

    fr->filename = filename;
    fr->filepath = filepath;
    fr->policy = -1;
    fr->display = -1;
    fr->verbosity = 5;
    fr->mil_version=mainwindow->mil_version();
    fr->create_policy = false;

    working_files_mutex.lock();
    working_files[full_file] = fr;
    working_files_mutex.unlock();

    to_add_files_mutex.lock();
    to_add_files[full_file] = new FileRegistered(*fr);
    to_add_files_mutex.unlock();

    add_unfinished_file(full_file);
    return 0;
}

//---------------------------------------------------------------------------
int WorkerFiles::add_attachment_to_list(const std::string& file, int policy, int display,
                                        int verbosity, const std::vector<std::string>& options, std::string& err)
{
    bool exists = false;
    FileRegistered *fr = NULL;

    working_files_mutex.lock();
    std::map<std::string, FileRegistered*>::iterator it = working_files.find(file);
    if (it != working_files.end() && it->second)
    {
        exists = true;
        bool same_options = true;
        for (size_t i = 0; i < it->second->options.size(); ++i)
        {
            size_t j = 0;
            for (; j < options.size(); ++j)
                if (options[j] == it->second->options[i])
                    break;

            if (j == options.size())
            {
                same_options = false;
                break;
            }
        }

        // nothing to do
        if (same_options && policy == it->second->policy &&
            display == it->second->display && verbosity == it->second->verbosity)
        {
            working_files_mutex.unlock();
            return 0;
        }

        fr = new_request(*it->second, policy);
    }
    else
        fr = new FileRegistered;
    working_files_mutex.unlock();

    if (!exists)
        fr->index = file_index++;

    fr->filename = file;
    fr->filepath = "";
    fr->policy = policy;
    fr->display = display;
    fr->verbosity = verbosity;
    fr->create_policy = false;
    for (size_t i = 0; i < options.size(); ++i)
        fr->options.push_back(options[i]);
    fr->mil_version=mainwindow->mil_version();

    if (exists)
    {
        to_update_files_mutex.lock();
        to_update_files[file] = new FileRegistered(*fr);
        to_update_files_mutex.unlock();
    }

    working_files_mutex.lock();

    if (exists)
        delete working_files[file];
    working_files[file] = fr;
    working_files_mutex.unlock();

    if (exists)
    {
        add_unfinished_file(file);
        return 0;
    }

    std::vector<std::string> vec;
    vec.push_back(file);

    int ret;
    std::vector<long> files_id;
    if ((ret = mainwindow->analyze(vec, false, false, options, files_id, err)) < 0)
    {
        mainwindow->set_str_msg_to_status_bar(err);
        return -1;
    }

    if (files_id.size() != 1)
    {
        err = "Internal error: analyze result is not correct, no id returned.";
        return -1;
    }

    working_files_mutex.lock();
    working_files[file]->file_id = files_id[0];
    working_files_mutex.unlock();

    // Not before, the worker thread forgets the files without ID
    add_unfinished_file(file);
    return 0;
}

//---------------------------------------------------------------------------
void WorkerFiles::add_unfinished_file(const std::string& file)
{
    unfinished_files_mutex.lock();
    unfinished_files.push_back(file);
    unfinished_files_mutex.unlock();
    wake_up();
}

//---------------------------------------------------------------------------
int WorkerFiles::update_policy_of_file_registered_from_file(long file_id, long policy, std::string& error)
{
    std::string file;
    FileRegistered* fr = NULL;
    working_files_mutex.lock();
    std::map<std::string, FileRegistered*>::iterator it = working_files.begin();
    for (; it != working_files.end(); ++it)
    {
        if (!it->second || it->second->file_id != file_id)
            continue;

        file = it->first;
        fr = it->second;
        break;
    }

    if (!fr)
    {
        // file is not existing
        error = "File not reachable";
        working_files_mutex.unlock();
        return -1;
    }

    // The result is already known if the policies were not modified since the last check
    const int policies_version = mainwindow->get_policies_version();
    if (fr->analyzed && fr->policy == policy && policies_version && fr->policies_version == policies_version)
    {
        working_files_mutex.unlock();
        return 0;
    }

    fr->policy = policy;
    fr->policies_version = 0;

    bool policy_valid = false, policy_has_info = false, policy_has_warning =false;
    if (!fr->analyzed)
    {
        error = "File not analyzed";
        working_files_mutex.unlock();
        return -1;
    }

    working_files_mutex.unlock();

    if (policy >= 0)
    {
        std::vector<size_t> policies_ids;
        std::vector<std::string> policies_contents;
        std::vector<MediaConchLib::Checker_ValidateRes*> res;
        std::map<std::string, std::string> options;
        policies_ids.push_back(policy);

        if (mainwindow->validate(MediaConchLib::report_Max, file,
                                 policies_ids, policies_contents, options, res, error) < 0)
            return -1;

        if (res.size() == 1)
        {
            policy_valid = res[0]->valid;
            policy_has_info = res[0]->has_info;
            policy_has_warning = res[0]->has_warning;
            for (size_t j = 0; j < res.size() ; ++j)
                delete res[j];
            res.clear();
        }
    }

    working_files_mutex.lock();
    working_files[file]->policy_valid = policy_valid;
    working_files[file]->policy_has_info = policy_has_info;
    working_files[file]->policy_has_warning = policy_has_warning;
    working_files[file]->policies_version = policies_version;
    FileRegistered tmp = *working_files[file];
    working_files_mutex.unlock();

    to_update_files_mutex.lock();
    to_update_files[file] = new FileRegistered(tmp);
    to_update_files_mutex.unlock();
    wake_up();
    return 0;
}

//---------------------------------------------------------------------------
void WorkerFiles::clear_files()
{
    working_files_mutex.lock();
    std::map<std::string, FileRegistered*> files = working_files;
    working_files.clear();
    working_files_mutex.unlock();

    to_add_files_mutex.lock();
    std::map<std::string, FileRegistered*>::iterator it = to_add_files.begin();
    for (; it != to_add_files.end(); ++it)
        delete it->second;
    to_add_files.clear();
    to_add_files_mutex.unlock();

    to_delete_files_mutex.lock();
    for (it = files.begin(); it != files.end(); ++it)
    {
        delete to_delete_files[it->first];
        to_delete_files[it->first] = it->second;
    }
    to_delete_all = true;
    to_delete_files_mutex.unlock();
    wake_up();
}

//---------------------------------------------------------------------------
void WorkerFiles::update_files_registered()
{
    const bool is_finished = update_unfinished_files();
    update_delete_files_registered();
    update_add_files_registered();
    update_update_files_registered();

    unfinished_files_mutex.lock();
    const bool is_waiting = !unfinished_files.empty();
    unfinished_files_mutex.unlock();
    if (!is_waiting)
        return;

    // Less and less often if nothing is finished, so the result of a short analysis is quickly available
    if (mainwindow->is_using_daemon())
        timer->start(check_delay_daemon);
    else if (is_finished)
        timer->start(0);
    else
        timer->start(qBound(check_delay_min, timer->interval() * 2, check_delay_max));
}

//---------------------------------------------------------------------------
void WorkerFiles::update_add_files_registered()
{
    std::vector<FileRegistered*> vec;
    to_add_files_mutex.lock();

    // If files were closed since update_delete_files_registered(), the next check deletes them before adding the new ones
    to_delete_files_mutex.lock();
    const bool is_deleting = to_delete_all || !to_delete_files.empty();
    to_delete_files_mutex.unlock();

    if (!is_deleting && to_add_files.size())
    {
        std::map<std::string, FileRegistered*>::iterator it = to_add_files.begin();
        for (; it != to_add_files.end(); ++it)
            vec.push_back(it->second);
        to_add_files.clear();
    }
    to_add_files_mutex.unlock();

    if (!vec.size())
        return;

    add_registered_files_to_db(vec);
    for (size_t i = 0; i < vec.size(); ++i)
        delete vec[i];
    vec.clear();
}

//---------------------------------------------------------------------------
void WorkerFiles::update_update_files_registered()
{
    std::vector<FileRegistered*> vec;
    to_update_files_mutex.lock();
    if (to_update_files.size())
    {
        std::map<std::string, FileRegistered*>::iterator it = to_update_files.begin();
        for (; it != to_update_files.end(); ++it)
        {
            if (!it->second)
                continue;

            vec.push_back(it->second);
            if (it->second->create_policy)
                mainwindow->create_policy_from_file(it->second);
        }
        to_update_files.clear();
    }
    to_update_files_mutex.unlock();

    if (!vec.size())
        return;

    update_registered_files_in_db(vec);
    for (size_t i = 0; i < vec.size(); ++i)
        delete vec[i];
    vec.clear();
}

//---------------------------------------------------------------------------
void WorkerFiles::update_delete_files_registered()
{
    std::vector<FileRegistered*> vec;
    std::vector<long> ids;

    to_delete_files_mutex.lock();
    std::map<std::string, FileRegistered*> files = to_delete_files;
    const bool is_all = to_delete_all;
    to_delete_files.clear();
    to_delete_all = false;
    to_delete_files_mutex.unlock();

    std::map<std::string, FileRegistered*>::iterator it = files.begin();
    for (; it != files.end(); ++it)
        vec.push_back(it->second);

    if (is_all)
        remove_all_registered_file_from_db();
    else if (vec.size())
        remove_registered_files_from_db(vec);

    if (!vec.size())
        return;

    // The analysis is still needed if the file has been requested again since
    working_files_mutex.lock();
    for (it = files.begin(); it != files.end(); ++it)
        if (it->second && working_files.find(it->first) == working_files.end())
            ids.push_back(it->second->file_id);
    mainwindow->checker_stop(ids);
    working_files_mutex.unlock();
    for (size_t i = 0; i < vec.size(); ++i)
        delete vec[i];
    vec.clear();
}

//---------------------------------------------------------------------------
// True if the analysis of a file is finished
bool WorkerFiles::update_unfinished_files()
{
    bool is_finished = false;
    std::string err;

    unfinished_files_mutex.lock();
    std::vector<std::string> files = unfinished_files;
    unfinished_files_mutex.unlock();

    std::vector<std::string> vec;
    for (size_t i = 0; i < files.size(); ++i)
    {
        if (isInterruptionRequested()) // Application is closing, the remaining files are checked at the next start
        {
            vec.insert(vec.end(), files.begin() + i, files.end());
            break;
        }

        FileRegistered* fr = get_file_registered_from_file(files[i]);
        if (!fr) // Removed
            continue;
        const FileRegistered request(*fr);

        MediaConchLib::Checker_StatusRes st_res;
        int ret = mainwindow->is_analyze_finished(files[i], st_res, err);
        if (ret < 0)
        {
            mainwindow->set_str_msg_to_status_bar(err);
            continue;
        }

        fr->analyzed = st_res.finished;
        if (st_res.finished)
        {
            fr->report_kind = MediaConchLib::report_MediaConch;
            if (st_res.tool)
                fr->report_kind = *st_res.tool;

            fr->generated_id = st_res.generated_id;

            std::vector<size_t> policies_ids;
            std::vector<std::string> policies_contents;
            std::map<std::string, std::string> options;
            std::vector<MediaConchLib::Checker_ValidateRes*> res;

            // The file is finished even if there is an error, e.g. if the policy was removed during the analysis
            if (mainwindow->validate((MediaConchLib::report)fr->report_kind, files[i],
                policies_ids, policies_contents, options, res, err) < 0)
                mainwindow->set_str_msg_to_status_bar(err);
            else if (!res.size())
                mainwindow->set_str_msg_to_status_bar("Internal error: Validate result is not correct.");
            else
            {
                fr->implementation_valid = res[0]->valid;
                fr->implementation_has_info = res[0]->has_info;
                fr->implementation_has_warning = res[0]->has_warning;
            }

            for (size_t j = 0; j < res.size(); ++j)
                delete res[j];
            res.clear();

            if (fr->policy >= 0)
            {
                policies_ids.push_back(fr->policy);
                const int policies_version = mainwindow->get_policies_version(); // Before the check, a policy may be modified during it

                if (mainwindow->validate(MediaConchLib::report_Max, files[i],
                    policies_ids, policies_contents, options, res, err) < 0)
                    mainwindow->set_str_msg_to_status_bar(err);
                else if (res.size())
                {
                    fr->policy_valid = res[0]->valid;
                    fr->policy_has_info = res[0]->has_info;
                    fr->policy_has_warning = res[0]->has_warning;
                    fr->policies_version = policies_version;
                }
                for (size_t j = 0; j < res.size(); ++j)
                    delete res[j];
                res.clear();
            }
        }
        else
        {
            fr->analyze_percent = 0.0;
            if (st_res.percent)
                fr->analyze_percent = *st_res.percent;
            vec.push_back(files[i]);
        }

        // The policy is created from the file only once, when the analysis is finished
        FileRegistered* to_update = new FileRegistered(*fr);
        if (fr->analyzed)
            fr->create_policy = false;
        else
            to_update->create_policy = false;

        int file_id = -1;
        working_files_mutex.lock();
        std::map<std::string, FileRegistered*>::iterator it = working_files.find(files[i]);
        if (it != working_files.end() && it->second && is_same_request(FileRegistered(*it->second), request))
        {
            if (fr->analyzed)
            {
                to_update_files_mutex.lock();
                if (to_update_files.find(files[i]) != to_update_files.end())
                    delete to_update_files[files[i]];
                to_update_files[files[i]] = to_update;
                to_update_files_mutex.unlock();
                file_id = fr->file_id;
            }
            else
                delete to_update; // The progress is not saved

            delete it->second;
            it->second = fr;
        }
        else
        {
            // Removed or requested again with other parameters during this pass
            if (fr->analyzed)
                vec.push_back(files[i]);
            delete to_update;
            delete fr;
        }
        working_files_mutex.unlock();

        if (file_id >= 0)
        {
            is_finished = true;
            Q_EMIT file_analyzed(file_id);
        }
    }

    unfinished_files_mutex.lock();
    for (size_t i = files.size(); i < unfinished_files.size(); ++i) // Added during this pass
        if (std::find(vec.begin(), vec.end(), unfinished_files[i]) == vec.end())
            vec.push_back(unfinished_files[i]);
    unfinished_files = vec;
    unfinished_files_mutex.unlock();
    return is_finished;
}

//---------------------------------------------------------------------------
void WorkerFiles::remove_file_registered_from_id(long file_id)
{
    std::string file;
    FileRegistered *fr = NULL;
    working_files_mutex.lock();
    std::map<std::string, FileRegistered*>::iterator it = working_files.begin();
    for (; it != working_files.end(); ++it)
    {
        if (!it->second)
            continue;

        if (it->second->file_id == file_id)
        {
            fr = it->second;
            file = it->first;
            it->second = NULL;
            working_files.erase(it);
            break;
        }
    }
    working_files_mutex.unlock();

    if (!fr)
        return;

    to_add_files_mutex.lock();
    if (to_add_files.find(file) != to_add_files.end())
    {
        delete to_add_files[file];
        to_add_files.erase(file);
    }
    to_add_files_mutex.unlock();

    to_delete_files_mutex.lock();
    delete to_delete_files[file];
    to_delete_files[file] = fr;
    to_delete_files_mutex.unlock();
    wake_up();
}

//---------------------------------------------------------------------------
void WorkerFiles::add_registered_file_to_db(const FileRegistered* file)
{
    if (!db)
        return;

    db->ui_add_file(file);
}

//---------------------------------------------------------------------------
void WorkerFiles::add_registered_files_to_db(const std::vector<FileRegistered*>& files)
{
    if (!db)
        return;

    for (size_t i = 0; i < files.size();)
    {
        std::vector<FileRegistered*> tmp;
        size_t j = 0;
        for (; j < 50 && i + j < files.size(); ++j)
            tmp.push_back(files[i + j]);
        db->ui_add_files(tmp);
        i += j;
    }
}

//---------------------------------------------------------------------------
void WorkerFiles::update_registered_file_in_db(const FileRegistered* file)
{
    if (!db)
        return;

    db->ui_update_file(file);
}

//---------------------------------------------------------------------------
void WorkerFiles::update_registered_files_in_db(const std::vector<FileRegistered*>& files)
{
    if (!db)
        return;

    // By group, there is a limit in the count of parameters of a request
    for (size_t i = 0; i < files.size(); i += 50)
        db->ui_update_files(std::vector<FileRegistered*>(files.begin() + i, files.begin() + std::min(i + 50, files.size())));
}

//---------------------------------------------------------------------------
void WorkerFiles::remove_registered_file_from_db(const FileRegistered* file)
{
    if (!db)
        return;

    db->ui_remove_file(file);
}

//---------------------------------------------------------------------------
void WorkerFiles::remove_registered_files_from_db(const std::vector<FileRegistered*>& files)
{
    if (!db)
        return;

    db->ui_remove_files(files);
}

//---------------------------------------------------------------------------
void WorkerFiles::remove_all_registered_file_from_db()
{
    if (!db)
        return;

    db->ui_remove_all_files();
}

//---------------------------------------------------------------------------
void WorkerFiles::get_registered_file_from_db(FileRegistered* file)
{
    if (!db || !file)
        return;

    db->ui_get_file(file);
}

//---------------------------------------------------------------------------
void WorkerFiles::fill_registered_files_from_db()
{
    if (!db)
        return;

    std::vector<FileRegistered*> vec;
    db->ui_get_elements(vec);

    std::vector<std::string> files;
    working_files_mutex.lock();
    for (size_t i = 0; i < vec.size(); ++i)
    {
        std::string err2;
        QString err;
        FileRegistered *fr = vec[i];
        bool force = false;

        std::string full_file(fr->filepath);
#ifdef WINDOWS
        if (full_file.size() && full_file[full_file.size() - 1] != '/' && full_file[full_file.size() - 1] != '\\')
            full_file += "/";
#else
        if (full_file.length())
            full_file += "/";
#endif
        full_file += fr->filename;

        //check if policy still exists
        MediaConchLib::Get_Policy p;
        if (fr->policy != -1 && mainwindow->policy_get(fr->policy, "JSON", p, err) < 0)
        {
            mainwindow->set_msg_to_status_bar(err);
            fr->policy = -1;
        }

        // reload or delete outdated results
        if (full_file.rfind("attachment", 0) != 0 && fr->mil_version != mainwindow->mil_version())
        {
            long id = mainwindow->checker_id_from_filename(full_file, fr->options, err2);
            MediaConchLib::Checker_FileInfo info;
            if (id < 0 || mainwindow->checker_file_information(id,info, err2) < 0)
            {
                remove_registered_file_from_db(fr);
                mainwindow->set_str_msg_to_status_bar("Information: outdated results deleted.");
                continue;
            }
            else
            {
                if (info.existing)
                    force = true;
                else
                {
                    remove_registered_file_from_db(fr);
                    mainwindow->set_str_msg_to_status_bar("Information: outdated results deleted.");
                    continue;
                }
            }
        }

        fr->index = file_index++;
        fr->analyzed = false;

        working_files[full_file] = fr;
        files.push_back(full_file);


        std::vector<std::string> tmp;
        tmp.push_back(full_file);

        int ret;
        std::vector<long> files_id;
        if ((ret = mainwindow->analyze(tmp, false, false, fr->options, files_id, err2)) < 0)
            mainwindow->set_str_msg_to_status_bar(err2);
        else if (!files_id.size())
            mainwindow->set_str_msg_to_status_bar("Internal error: Analyze result is not correct.");
        else
            fr->file_id = files_id[0];
    }
    working_files_mutex.unlock();

    unfinished_files_mutex.lock();
    for (size_t i = 0; i < files.size(); ++i)
        unfinished_files.push_back(files[i]);
    unfinished_files_mutex.unlock();
}

}
