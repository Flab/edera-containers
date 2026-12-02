//
// Created by Fabio Gagliardi on 18/11/18.
//

#ifndef EDERA_COMPONENTS_H
#define EDERA_COMPONENTS_H

#include <mutex>
#include <shared_mutex>
#include <type_traits>
#include <utility>

#include "edera/ecs/entities.h"
#include "edera/hash_table/hooks_hstable.h"
#include "edera/array/hooks_array.h"


namespace edera{
    namespace ecs{


        //=====================================================================================
        //  component<T>: the T data of the entities that have it, packed in an array
        //
        //  - three parts, each in a node of the ecs_manager allocators:
        //      data   : the T values, contiguous (iterate get_array() in a system)
        //      list   : list[i] = hash of the entity that owns data[i]
        //      table  : entity hash -> index in data
        //  - pop() moves the last element into the hole: indices and pointers change
        //  - a handle, like hooks_array: copies see the same data, the destructor frees
        //    nothing (the memory belongs to the ecs_manager)
        //  - null until got from an ecs_manager: get_component(signature) of a signature
        //    never registered gives a null handle, check valid()
        //  - memory is explicit: push() into a full component aborts (check full(), expand())
        //  - T must be trivially destructible (the ecs_manager never runs destructors) and
        //    trivially relocatable (expand() moves the bytes)
        //  - THREAD SAFETY (see ecs_manager): push(), pop() and expand() take the manager
        //    lock (exclusive); the other functions do not lock: hold shared_access() around
        //    them while other threads may change the ecs
        //=====================================================================================
        template <typename T>
        class component
        {
            static_assert(std::is_trivially_destructible<T>::value, "ecs::component: T must be trivially destructible");

            friend class ecs_manager;

        public:
            using table = hooks_hstable<size_t>;
            using array = hooks_array<T>;
            using list  = hooks_array<entity::id>;

        public:
            component()  = default;
            ~component() = default;


            //==================
            //----PUSH & POP
            //==================
            //nullptr if the entity already has this component (the old value is kept); an empty entity aborts
            T* push(const T &_data, const entity &_e){
                std::unique_lock<std::shared_mutex> lock{_access()};
                EDERA_MEM_ASSERT(!m_data.full());
                if(m_table.insert(_e.hash_id, m_data.size()) == nullptr)
                    return nullptr;
                m_list.push(_e.hash_id);
                return &m_data.emplace(_data);
            }//()


            //false if the entity does not have this component
            bool pop(const entity &_e){
                std::unique_lock<std::shared_mutex> lock{_access()};
                size_t *_index = m_table.find(_e.hash_id);
                if(_index == nullptr)
                    return false;

                const size_t index = *_index;
                const size_t last  = m_data.size() - 1;
                if(index != last){
                    //the last element fills the hole: its entity now points here
                    const entity::id last_hash = m_list[last];
                    m_data[index] = std::move(m_data[last]);
                    m_list[index] = last_hash;
                    *m_table.find(last_hash) = index;
                }//-

                m_data.pop();
                m_list.pop();
                m_table.remove(_e.hash_id);
                return true;
            }//()


            //==============
            //----FIND
            //==============
            //nullptr if the entity does not have this component
            T* find(const entity &_e){
                const size_t *_index = m_table.find(_e.hash_id);
                return _index ? &m_data[*_index] : nullptr;
            }//()

            const T* find(const entity &_e)const{
                const size_t *_index = m_table.find(_e.hash_id);
                return _index ? &m_data[*_index] : nullptr;
            }//()

            bool contains(const entity &_e)const{
                return find(_e) != nullptr;
            }//()


            //================
            //----GET DATA
            //================
            array& get_array(){
                return m_data;
            }//()

            const array& get_array()const{
                return m_data;
            }//()

            T*       begin()      { return m_data.begin(); }
            T*       end()        { return m_data.end(); }
            const T* begin()const { return m_data.begin(); }
            const T* end()const   { return m_data.end(); }

            T& operator [](size_t index){
                return m_data[index];
            }//()

            const T& operator [](size_t index)const{
                return m_data[index];
            }//()

            //the entity that owns element index
            entity entity_at(size_t index)const{
                return entity{m_list[index]};
            }//()


            //==============
            //----EXPAND
            //==============
            //room for numof_elements more; pointers taken before are invalidated
            void expand(size_t numof_elements){
                std::unique_lock<std::shared_mutex> lock{_access()};
                m_data.expand(numof_elements);
                m_list.expand(numof_elements);
                m_table.expand(numof_elements);
            }//()


            //================
            //----GET INFO
            //================
            bool   valid()const   { return m_data.valid(); }
            size_t size()const    { return m_data.size(); }
            size_t capacity()const{ return m_data.capacity(); }
            bool   empty()const   { return m_data.empty(); }
            bool   full()const    { return m_data.full(); }


        private:
            std::shared_mutex& _access(){
                EDERA_MEM_ASSERT(m_ptr_access != nullptr);   //null handle
                return *m_ptr_access;
            }//()

            void _reserve(ecs_allocator &_allocator, size_t numof_elements, uint32_t signature){
                m_table.reserve(_allocator.table_allocator, numof_elements, signature);
                m_data.reserve (_allocator.data_allocator,  numof_elements, signature);
                m_list.reserve (_allocator.list_allocator,  numof_elements, signature);
            }//()

            void _hook_index(ecs_allocator &_allocator, size_t index){
                m_table.initialize_from_index(_allocator.table_allocator, index);
                m_data.initialize_from_index (_allocator.data_allocator,  index);
                m_list.initialize_from_index (_allocator.list_allocator,  index);
            }//()

            void _hook_signature(ecs_allocator &_allocator, uint32_t signature){
                m_table.initialize_from_signature(_allocator.table_allocator, signature);
                m_data.initialize_from_signature (_allocator.data_allocator,  signature);
                m_list.initialize_from_signature (_allocator.list_allocator,  signature);
            }//()


        private:
            table m_table;
            array m_data;
            list  m_list;
            std::shared_mutex *m_ptr_access = nullptr;   //the ecs_manager lock
        };//[]

    }//{}
}//{}


#endif //EDERA_COMPONENTS_H
